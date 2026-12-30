#include "physics/beam_object.h"

#include "physics/fast_math.h"

#include <cmath>
#include <limits>

namespace beamng {

namespace {

float projectOnSegment(const Vector3& point, const Vector3& start, const Vector3& end)
{
    const Vector3 segment = start - end;
    return dot(start - point, segment) / (lengthSquared(segment) + kTiny);
}

bool insideSegment(float fraction)
{
    return fraction >= 0.0f && fraction <= 1.0f;
}

}

bool BeamObject::hasRail(int id) const
{
    return id >= 0 && id < static_cast<int>(rails_.size());
}

int BeamObject::addRail(bool looped)
{
    Rail rail;
    rail.looped = looped;
    rails_.push_back(rail);
    initialRails_.push_back(rail);
    return static_cast<int>(rails_.size()) - 1;
}

int BeamObject::addRailLink(int railId, int nodeId, bool capped, bool broken)
{
    if (!hasRail(railId) || !hasNode(nodeId))
        return kNoRailLink;

    std::vector<RailLink>& links = rails_[railId].links;
    const RailLink link{nodeId, capped, broken};
    if (rails_[railId].looped) {
        if (links.empty())
            links.push_back(link);
        else
            links.back() = link;
        links.push_back(RailLink(links.front()));
        initialRails_[railId].links = links;
        return static_cast<int>(links.size()) - 2;
    }
    links.push_back(link);
    initialRails_[railId].links = links;
    return static_cast<int>(links.size()) - 1;
}

void BeamObject::breakRails(int beamId)
{
    if (!hasBeam(beamId))
        return;
    const Beam& beam = beams_[beamId];
    for (Rail& rail : rails_) {
        for (int i = 0; i < rail.segmentCount(); ++i) {
            const int start = rail.links[i].node;
            const int end = rail.links[i + 1].node;
            if ((start == beam.node1 && end == beam.node2) || (start == beam.node2 && end == beam.node1))
                rail.links[i].broken = true;
        }
    }
}

int BeamObject::addSlidenode(const SlidenodeDescription& description)
{
    if (!hasNode(description.node) || (description.rail != kNoRail && !hasRail(description.rail)))
        return -1;

    Slidenode slidenode;
    slidenode.node = description.node;
    slidenode.rail = description.rail;
    slidenode.tolerance = maximum(description.tolerance, 0.0f);
    slidenode.spring = maximum(description.spring, 0.0f);
    slidenode.capSpring = slidenode.spring;
    slidenode.strength = maximum(description.strength, 0.0f);
    slidenode.capStrength = maximum(description.capStrength, 0.0f);
    slidenodes_.push_back(slidenode);

    const int id = static_cast<int>(slidenodes_.size()) - 1;
    if (description.attached)
        attachToNearestLink(slidenodes_[id], description.snapToRail);
    initialSlidenodes_.push_back(slidenodes_[id]);
    return id;
}

bool BeamObject::attachSlidenode(int id, int railId)
{
    if (id < 0 || id >= static_cast<int>(slidenodes_.size()) || (railId != kNoRail && !hasRail(railId)))
        return false;
    slidenodes_[id].rail = railId;
    return attachToNearestLink(slidenodes_[id], false);
}

void BeamObject::detachSlidenode(int id)
{
    if (id >= 0 && id < static_cast<int>(slidenodes_.size()))
        slidenodes_[id].link = kNoRailLink;
}

BeamObject::RailPoint BeamObject::nearestRailPoint(int nodeId, int railId) const
{
    const Vector3& position = nodes_[nodeId].position;
    const Rail& rail = rails_[railId];
    RailPoint nearest;
    nearest.rail = railId;
    nearest.distance = std::numeric_limits<float>::max();

    const auto consider = [&](int link, float fraction, const Vector3& toRail) {
        const float distance = length(toRail);
        if (nearest.distance > distance) {
            nearest.link = link;
            nearest.fraction = fraction;
            nearest.distance = distance;
            nearest.offset = {-toRail.x, -toRail.y, -toRail.z};
        }
    };

    for (int i = 0; i < rail.segmentCount(); ++i) {
        if (rail.links[i].broken)
            continue;
        const Vector3& start = nodes_[rail.links[i].node].position;
        const Vector3& end = nodes_[rail.links[i + 1].node].position;
        const float fraction = projectOnSegment(position, start, end);
        if (insideSegment(fraction))
            consider(i, fraction, (start - position) - (start - end) * fraction);
        else
            consider(i, 0.0f, start - position);
    }
    if (rail.segmentCount() >= 1)
        consider(rail.segmentCount() - 1, 1.0f, nodes_[rail.links.back().node].position - position);
    return nearest;
}

bool BeamObject::attachToNearestLink(Slidenode& slidenode, bool snapToRail)
{
    RailPoint nearest;
    nearest.distance = std::numeric_limits<float>::max();
    if (slidenode.rail != kNoRail) {
        nearest = nearestRailPoint(slidenode.node, slidenode.rail);
    } else {
        for (int railId = 0; railId < static_cast<int>(rails_.size()); ++railId) {
            const RailPoint candidate = nearestRailPoint(slidenode.node, railId);
            if (candidate.distance < nearest.distance)
                nearest = candidate;
        }
    }

    slidenode.link = nearest.link;
    if (nearest.link == kNoRailLink)
        return false;
    slidenode.rail = nearest.rail;

    if (snapToRail && nearest.distance > slidenode.tolerance) {
        const Rail& rail = rails_[nearest.rail];
        const Vector3& start = nodes_[rail.links[nearest.link].node].position;
        const Vector3& end = nodes_[rail.links[nearest.link + 1].node].position;
        const float scale = slidenode.tolerance / (nearest.distance + kTiny);
        Node& node = nodes_[slidenode.node];
        node.position = (start + (end - start) * nearest.fraction) + nearest.offset * scale;
        node.worldPosition = node.position + origin_;
        node.initialPosition = node.position;
    }
    return true;
}

bool BeamObject::pullTowardsRailEnd(Slidenode& slidenode, int linkNode, float spring, float strength)
{
    Node& node = nodes_[slidenode.node];
    Node& end = nodes_[linkNode];
    const Vector3 offset = node.position - end.position;
    const float distance = length(offset);
    const float force = spring * maximum(distance - slidenode.tolerance, 0.0f);
    if (strength <= force)
        return false;
    const Vector3 pull = offset * (force / (distance + kTiny));
    node.force -= pull;
    end.force += pull;
    return true;
}

void BeamObject::applySlidenodeForces()
{
    for (Slidenode& slidenode : slidenodes_) {
        if (slidenode.link == kNoRailLink)
            continue;
        const Rail& rail = rails_[slidenode.rail];
        if (rail.links[slidenode.link].broken) {
            slidenode.link = kNoRailLink;
            continue;
        }

        const auto fractionOn = [&](int link) {
            return projectOnSegment(nodes_[slidenode.node].position,
                                    nodes_[rail.links[link].node].position,
                                    nodes_[rail.links[link + 1].node].position);
        };

        float fraction = fractionOn(slidenode.link);
        if (!insideSegment(fraction)) {
            const bool forward = fraction >= 0.0f;
            const RailLink& boundary = rail.links[slidenode.link + (forward ? 1 : 0)];
            if (boundary.capped
                && pullTowardsRailEnd(slidenode, boundary.node, slidenode.capSpring, slidenode.capStrength))
                continue;

            const int startLink = slidenode.link;
            const int lastLink = rail.segmentCount() - 1;
            int link = startLink;
            bool turnedBack = false;
            for (;;) {
                link += forward ? 1 : -1;
                if (link < 0 || link > lastLink) {
                    if (!rail.looped) {
                        link = kNoRailLink;
                        break;
                    }
                    link = forward ? 0 : lastLink;
                }
                if (rail.links[link].broken || link == startLink) {
                    link = kNoRailLink;
                    break;
                }
                fraction = fractionOn(link);
                if (insideSegment(fraction))
                    break;
                if ((fraction >= 0.0f) != forward) {
                    turnedBack = true;
                    break;
                }
            }

            slidenode.link = link;
            if (link == kNoRailLink)
                continue;
            if (turnedBack) {
                const int corner = rail.links[link + (fraction > 1.0f ? 1 : 0)].node;
                if (pullTowardsRailEnd(slidenode, corner, slidenode.spring, slidenode.strength))
                    continue;
            }
        }

        Node& node = nodes_[slidenode.node];
        Node& start = nodes_[rail.links[slidenode.link].node];
        Node& end = nodes_[rail.links[slidenode.link + 1].node];
        const Vector3 toRail = (start.position - node.position) - (start.position - end.position) * fraction;
        const float distance = length(toRail);
        const float force = slidenode.spring * maximum(distance - slidenode.tolerance, 0.0f);
        if (force >= slidenode.strength) {
            slidenode.link = kNoRailLink;
            continue;
        }
        const Vector3 pull = toRail * (force / (distance + kTiny));
        node.force += pull;
        start.force -= pull * (1.0f - fraction);
        end.force -= pull * fraction;
    }
}

}
