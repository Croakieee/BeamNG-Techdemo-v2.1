#include "physics/beam_object.h"

#include "physics/fast_math.h"

#include <cmath>

namespace beamng {

namespace {

constexpr float kDeformedLength = 0.0001f;

float rowSum(const Vector3& a, const Vector3& b)
{
    return (a.y * b.y + a.x * b.x) + a.z * b.z;
}

Vector3 unitVector(const Vector3& v)
{
    return v * (1.0f / std::sqrt(dot(v, v)));
}

}

void BeamObject::setGravity(float gravity)
{
    settings_.gravity = gravity;
    for (Node& node : nodes_)
        node.weight = node.mass * gravity;
}

void BeamObject::applyForce(int nodeId, int towardsNodeId, float force)
{
    if (!hasNode(nodeId) || !hasNode(towardsNodeId))
        return;
    const Vector3 offset = nodes_[towardsNodeId].position - nodes_[nodeId].position;
    nodes_[nodeId].force += (offset * (1.0f / std::sqrt(rowSum(offset, offset)))) * force;
}

float BeamObject::applyTorque(int node1, int node2, int node3, float torque)
{
    if (!hasNode(node1) || !hasNode(node2) || !hasNode(node3))
        return 0.0f;
    const Vector3 axis = nodes_[node2].position - nodes_[node1].position;
    const Vector3 arm = nodes_[node3].position - nodes_[node2].position;
    const Vector3 tangent = cross(axis, arm);
    const float scale = (1.0f / std::sqrt(rowSum(axis, axis))) * (1.0f / rowSum(arm, arm));
    const Vector3 force = tangent * (scale * torque);
    nodes_[node3].force += force;
    nodes_[node2].force -= force;
    return rowSum(nodes_[node3].velocity - nodes_[node2].velocity, tangent) * scale;
}

void BeamObject::setBeamLength(int id, float length)
{
    if (hasBeam(id))
        beams_[id].restLength = length;
}

void BeamObject::setBeamLengthReferenceRatio(int id, float ratio)
{
    if (hasBeam(id))
        beams_[id].restLength = beams_[id].referenceLength * ratio;
}

float BeamObject::distanceBetweenBeamNodes(const Beam& beam) const
{
    const Vector3 offset = nodes_[beam.node1].position - nodes_[beam.node2].position;
    return std::sqrt(rowSum(offset, offset)) + kTiny;
}

float BeamObject::beamForce(int id) const
{
    if (!hasBeam(id) || beamIsBroken(id))
        return 0.0f;
    const Node& node1 = nodes_[beams_[id].node1];
    const Node& node2 = nodes_[beams_[id].node2];
    const Vector3 offset = node2.position - node1.position;
    return rowSum(node1.force - node2.force, offset) / (std::sqrt(rowSum(offset, offset)) + kTiny);
}

float BeamObject::nodeForceAlongBeam(int nodeId, int beamId) const
{
    if (!hasBeam(beamId) || beamIsBroken(beamId) || !hasNode(nodeId))
        return 0.0f;
    const Vector3 offset = nodes_[beams_[beamId].node2].position - nodes_[beams_[beamId].node1].position;
    return rowSum(nodes_[nodeId].force, offset) / (std::sqrt(rowSum(offset, offset)) + kTiny);
}

float BeamObject::nodeForceTowards(int nodeId, int towardsNodeId) const
{
    if (!hasNode(nodeId) || !hasNode(towardsNodeId) || nodeId == towardsNodeId)
        return 0.0f;
    const Vector3 offset = nodes_[towardsNodeId].position - nodes_[nodeId].position;
    return rowSum(nodes_[nodeId].force, offset) * (1.0f / std::sqrt(rowSum(offset, offset) + kTiny));
}

float BeamObject::nodeVelocityTowards(int nodeId, int towardsNodeId) const
{
    if (!hasNode(nodeId) || !hasNode(towardsNodeId) || nodeId == towardsNodeId)
        return 0.0f;
    const Vector3 offset = nodes_[towardsNodeId].position - nodes_[nodeId].position;
    return rowSum(nodes_[nodeId].velocity, offset * (1.0f / std::sqrt(rowSum(offset, offset))));
}

bool BeamObject::inWater(int nodeId) const
{
    return hasNode(nodeId) && nodes_[nodeId].mediumDensity > kAirDensity;
}

bool BeamObject::beamIsBroken(int id) const
{
    return hasBeam(id) && beams_[id].type == BeamType::Broken;
}

float BeamObject::beamRestLength(int id) const
{
    return hasBeam(id) ? beams_[id].restLength : 0.0f;
}

float BeamObject::beamReferenceLength(int id) const
{
    return hasBeam(id) ? beams_[id].referenceLength : 0.0f;
}

float BeamObject::beamLength(int id) const
{
    return hasBeam(id) ? distanceBetweenBeamNodes(beams_[id]) : 0.0f;
}

float BeamObject::beamLengthRestRatio(int id) const
{
    if (!hasBeam(id))
        return 0.0f;
    const Vector3 offset = nodes_[beams_[id].node1].position - nodes_[beams_[id].node2].position;
    const float squared = rowSum(offset, offset);
    const float length = (1.0f / std::sqrt(squared + kTiny)) * squared;
    return beams_[id].restLength != 0.0f ? length / beams_[id].restLength : length;
}

float BeamObject::beamLengthReferenceRatio(int id) const
{
    return hasBeam(id) ? beams_[id].restLength / beams_[id].referenceLength : 0.0f;
}

float BeamObject::beamCurrentLengthReferenceRatio(int id) const
{
    return hasBeam(id) ? distanceBetweenBeamNodes(beams_[id]) / beams_[id].referenceLength : 0.0f;
}

float BeamObject::hydroDisplacement(int id) const
{
    if (!hasBeam(id) || beamIsBroken(id))
        return 0.0f;
    return beams_[id].restLength - distanceBetweenBeamNodes(beams_[id]);
}

float BeamObject::hydroDisplacementFrom(int id, float ratio) const
{
    if (!hasBeam(id) || beamIsBroken(id))
        return 0.0f;
    return beams_[id].referenceLength * ratio - distanceBetweenBeamNodes(beams_[id]);
}

float BeamObject::heading() const
{
    if (!hasNode(referenceNodes_.reference) || !hasNode(referenceNodes_.back))
        return 0.0f;
    const Vector3 forward = direction();
    return static_cast<float>(std::atan2(static_cast<double>(forward.x), static_cast<double>(-forward.y)));
}

Vector3 BeamObject::direction() const
{
    if (!hasNode(referenceNodes_.reference) || !hasNode(referenceNodes_.back))
        return {};
    return unitVector(nodes_[referenceNodes_.reference].position - nodes_[referenceNodes_.back].position);
}

Vector3 BeamObject::directionUp() const
{
    if (!hasNode(referenceNodes_.reference) || !hasNode(referenceNodes_.up))
        return {};
    return unitVector(nodes_[referenceNodes_.up].position - nodes_[referenceNodes_.reference].position);
}

Vector3 BeamObject::centerOfGravity(bool withoutWheels) const
{
    float mass = 0.0f;
    Vector3 weighted;
    for (const Node& node : nodes_) {
        if (withoutWheels && node.wheel != kNoWheel)
            continue;
        mass += node.mass;
        weighted += node.position * node.mass;
    }
    return referencePosition() + weighted * (1.0f / mass);
}

Vector3 BeamObject::velocity() const
{
    return hasNode(referenceNode_) ? nodes_[referenceNode_].velocity : Vector3{};
}

BeamStatistics BeamObject::statistics() const
{
    BeamStatistics result;
    result.beamCount = beamCount();
    result.nodeCount = nodeCount();
    result.wheelCount = wheelCount();
    for (const Beam& beam : beams_) {
        if (beam.type == BeamType::Broken)
            ++result.brokenBeams;
        else if (std::fabs(beam.restLength - beam.referenceLength) > kDeformedLength)
            ++result.deformedBeams;
    }
    for (const Node& node : nodes_) {
        if (node.wheel != kNoWheel)
            result.wheelWeight += node.mass;
        result.totalWeight += node.mass;
    }
    return result;
}

}
