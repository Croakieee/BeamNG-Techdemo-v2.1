#include "physics/beam_object.h"

#include "physics/fast_math.h"

#include <cmath>

namespace beamng {

namespace {

constexpr float kContactRange = 0.025f;
constexpr float kFlipDepth = -0.015f;
constexpr float kOuterStiffness = 25.0f;
constexpr float kInnerStiffness = 99.99999237060547f;

float preciseDot(const Vector3& a, const Vector3& b)
{
    return static_cast<float>(static_cast<double>(a.y) * b.y + static_cast<double>(a.x) * b.x + static_cast<double>(a.z) * b.z);
}

float weightedSum(float value1, float value2, float value3, float weight1, float weight2, float weight3)
{
    return (value2 * weight2 + value1 * weight1) + value3 * weight3;
}

}

void BeamObject::findTriangleContacts(int objectIndex, const std::vector<BeamObject*>& objects, const NodeBroadphase& broadphase,
                                      const std::vector<GroundModel>& groundModels)
{
    selfReactions_.clear();
    outsideHits_.clear();

    for (int id = 0; id < triangleCount(); ++id) {
        CollisionTriangle& triangle = triangles_[id];
        if (triangle.state != TriangleState::Active)
            continue;
        if (triangle.stepsUntilSearch > 0) {
            --triangle.stepsUntilSearch;
            continue;
        }

        const Node& node1 = nodes_[triangle.node1];
        const Node& node2 = nodes_[triangle.node2];
        const Node& node3 = nodes_[triangle.node3];
        const float margin = static_cast<float>(triangle.searchRange) * kContactRange;
        broadphase.query(node1.worldPosition, node2.worldPosition, node3.worldPosition, margin, candidates_);

        bool anyCandidate = false;
        Vector3 weight2Axis;
        Vector3 weight3Axis;
        for (const NodeReference& candidate : candidates_) {
            const BeamObject& other = *objects[candidate.object];
            const Node& node = other.nodes_[candidate.node];
            Vector3 offset = node.position - node1.position;
            if (candidate.object == objectIndex) {
                if (!node.selfCollides || node.collisionGroup == node1.collisionGroup
                    || node.collisionGroup == node2.collisionGroup || node.collisionGroup == node3.collisionGroup)
                    continue;
            } else {
                offset = offset + (other.origin_ - origin_);
            }

            if (!anyCandidate) {
                anyCandidate = true;
                weight2Axis = cross(node3.position - node1.position, triangle.normal) * triangle.inverseDoubleArea;
                weight3Axis = cross(triangle.normal, node2.position - node1.position) * triangle.inverseDoubleArea;
            }

            const float distance = dot(triangle.normal, offset);
            if (distance > kContactRange || distance < -kContactRange)
                continue;
            const float weight2 = preciseDot(weight2Axis, offset);
            const float weight3 = dot(weight3Axis, offset);
            if (weight2 < 0.0f || weight2 > 1.0f || weight3 < 0.0f || weight3 + weight2 > 1.0f)
                continue;

            const TriangleHit hit{id, candidate.object, candidate.node, weight2, weight3, distance};
            if (candidate.object == objectIndex)
                resolveTriangleHit(hit, *this, groundModels, selfReactions_, false);
            else
                outsideHits_.push_back(hit);
        }

        if (anyCandidate) {
            triangle.searchRange /= 2;
            if (triangle.searchRange < 1)
                triangle.searchRange = 1;
        } else {
            triangle.stepsUntilSearch = triangle.searchRange - 1;
            if (triangle.searchRange < kMaxSearchRange)
                ++triangle.searchRange;
        }
    }

    applyReactions(selfReactions_);
}

void BeamObject::resolveOutsideContacts(const std::vector<BeamObject*>& objects, const std::vector<GroundModel>& groundModels, bool report)
{
    outsideReactions_.clear();
    for (const TriangleHit& hit : outsideHits_)
        resolveTriangleHit(hit, *objects[hit.object], groundModels, outsideReactions_, report);
    applyReactions(outsideReactions_);
}

void BeamObject::resolveTriangleHit(const TriangleHit& hit, BeamObject& other, const std::vector<GroundModel>& groundModels,
                                    std::vector<TriangleReaction>& reactions, bool report)
{
    const CollisionTriangle& triangle = triangles_[hit.triangle];
    const Node& node1 = nodes_[triangle.node1];
    const Node& node2 = nodes_[triangle.node2];
    const Node& node3 = nodes_[triangle.node3];
    Node& node = other.nodes_[hit.node];

    const float weight2 = hit.weight2;
    const float weight3 = hit.weight3;
    const float weight1 = (1.0f - weight2) - weight3;
    const bool inside = hit.distance < kFlipDepth;
    const Vector3 normal = inside ? Vector3{-triangle.normal.x, -triangle.normal.y, -triangle.normal.z} : triangle.normal;

    const Vector3 relativeVelocity = ((node.velocity - node1.velocity * weight1) - node2.velocity * weight2) - node3.velocity * weight3;
    const float normalVelocity = dot(relativeVelocity, normal);
    const float nodePush = dot(node.force, normal);
    const float effectiveMass = minimum(node.massOverTimeStep,
                                        weightedSum(node1.massOverTimeStep, node2.massOverTimeStep, node3.massOverTimeStep,
                                                    weight1, weight2, weight3));

    float stoppingForce = -(effectiveMass * normalVelocity);
    if (normalVelocity < 0.0f) {
        const float trianglePush = (dot(node1.force, normal) * weight1 + dot(node2.force, normal) * weight2)
                                 + dot(node3.force, normal) * weight3;
        if (trianglePush > 0.0f) {
            const float penetration = inside ? (hit.distance + kContactRange) * kInnerStiffness
                                             : (kContactRange - hit.distance) * kOuterStiffness;
            stoppingForce = penetration * penetration * trianglePush + stoppingForce;
        }
    }

    const float normalForce = stoppingForce - nodePush;
    if (normalForce <= 0.0f)
        return;

    const GroundModel& surface = groundModels[triangle.groundModel];
    const Vector3 slip = relativeVelocity - normal * normalVelocity;
    const float grip = surface.strength * normalForce * node.frictionCoefficient;
    const float staticLimit = surface.staticFrictionCoefficient * grip;
    const Vector3 holdingForce = slip * node.massOverTimeStep + (node.force - normal * nodePush);

    float slipSpeed = 0.0f;
    float drag = 0.0f;
    Vector3 force;
    if (staticLimit * staticLimit <= lengthSquared(holdingForce)) {
        slipSpeed = length(slip);
        const float stribeckRatio = (1.0f / surface.stribeckVelocity) * slipSpeed;
        const float friction = (surface.staticFrictionCoefficient - surface.slidingFrictionCoefficient)
                             * fastExp(-(stribeckRatio * stribeckRatio)) + surface.slidingFrictionCoefficient;
        drag = minimum(friction * grip / (slipSpeed + kTiny) + surface.hydrodynamicFriction, node.massOverTimeStep);
        force = normal * normalForce - slip * drag;
    } else {
        force = (normal * stoppingForce - node.force) - slip * node.massOverTimeStep;
    }

    if (report && node.mediumDensity <= kAirDensity)
        other.reportContact(hit.node, normal, surface, normalVelocity, slipSpeed, drag, 0.0f, -normalForce);
    node.force += force;
    reactions.push_back({force, weight1, weight2, weight3, hit.triangle});
}

void BeamObject::applyReactions(const std::vector<TriangleReaction>& reactions)
{
    for (const TriangleReaction& reaction : reactions) {
        const CollisionTriangle& triangle = triangles_[reaction.triangle];
        nodes_[triangle.node1].force -= reaction.force * reaction.weight1;
        nodes_[triangle.node2].force -= reaction.force * reaction.weight2;
        nodes_[triangle.node3].force -= reaction.force * reaction.weight3;
    }
}

}
