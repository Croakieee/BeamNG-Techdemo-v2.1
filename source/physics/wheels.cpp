#include "physics/beam_object.h"

#include "physics/fast_math.h"

#include <cmath>

namespace beamng {

namespace {

constexpr float kBrakeSlipAngle = 0.1f;
constexpr float kInverseBrakeSlipAngle = 10.0f;

struct Lever {
    Vector3 tangent;
    float inverseSquaredRadius = 0.0f;
};

Lever leverAround(const Vector3& axis, const Vector3& offset)
{
    const Vector3 radius = offset - axis * dot(offset, axis);
    return {cross(axis, radius), 1.0f / (lengthSquared(radius) + kTiny)};
}

float signOf(float value)
{
    return value > 0.0f ? 1.0f : (value < 0.0f ? -1.0f : 0.0f);
}

}

int BeamObject::addWheel(int node1, int node2, int armNode)
{
    if (static_cast<int>(wheels_.size()) >= kMaxWheels || !hasNode(node1) || !hasNode(node2))
        return -1;

    Wheel wheel;
    wheel.node1 = node1;
    wheel.node2 = node2;
    if (hasNode(armNode)) {
        const Vector3& arm = nodes_[armNode].position;
        const bool nearFirst = lengthSquared(arm - nodes_[node2].position) > lengthSquared(arm - nodes_[node1].position);
        wheel.armNode = armNode;
        wheel.hubNode = nearFirst ? node1 : node2;
    }
    wheels_.push_back(wheel);
    return wheelCount() - 1;
}

void BeamObject::addWheelNode(int wheelId, int nodeId)
{
    if (wheelId < 0 || wheelId >= wheelCount() || !hasNode(nodeId))
        return;
    wheels_[wheelId].nodes.push_back(nodeId);
    nodes_[nodeId].wheel = wheelId;
}

void BeamObject::resetWheels()
{
    for (Wheel& wheel : wheels_) {
        wheel.angularVelocity = 0.0f;
        wheel.brakeAngle = 0.0f;
        wheel.torque = 0.0f;
        wheel.lastTorque = 0.0f;
    }
}

void BeamObject::applyWheelForces(float timeStep)
{
    for (Wheel& wheel : wheels_) {
        const Vector3 center = nodes_[wheel.node1].position;
        const Vector3 axle = nodes_[wheel.node2].position - center;
        const Vector3 axis = axle * (1.0f / std::sqrt(lengthSquared(axle) + kTiny));
        const float share = wheel.nodes.empty() ? 0.0f : 1.0f / static_cast<float>(wheel.nodes.size());

        float spin = 0.0f;
        if (wheel.brakingTorque == 0.0f || wheel.armNode == kNoNode) {
            const float nodeTorque = share * wheel.torque;
            for (const int id : wheel.nodes) {
                Node& node = nodes_[id];
                const Lever lever = leverAround(axis, node.position - center);
                node.force += lever.tangent * (lever.inverseSquaredRadius * nodeTorque);
                spin += dot(node.velocity, lever.tangent) * lever.inverseSquaredRadius;
            }
            wheel.brakeAngle = 0.0f;
            wheel.angularVelocity = share * spin;
            wheel.lastTorque = nodeTorque;
            continue;
        }

        thread_local std::vector<Lever> levers;
        levers.clear();
        float outsideTorque = 0.0f;
        for (const int id : wheel.nodes) {
            const Node& node = nodes_[id];
            const Lever lever = leverAround(axis, node.position - center);
            levers.push_back(lever);
            spin += dot(node.velocity, lever.tangent) * lever.inverseSquaredRadius;
            outsideTorque += dot(node.force, lever.tangent);
        }
        wheel.angularVelocity = share * spin;

        Node& arm = nodes_[wheel.armNode];
        Node& hub = nodes_[wheel.hubNode];
        const Lever armLever = leverAround(axis, arm.position - hub.position);
        const float armSpin = dot(arm.velocity - hub.velocity, armLever.tangent) * armLever.inverseSquaredRadius;
        const float angle = (armSpin - wheel.angularVelocity) * timeStep + wheel.brakeAngle;
        const float angleSize = std::fabs(angle);
        const float direction = signOf(angle);
        wheel.brakeAngle = angle;

        const float brake = angleSize >= kBrakeSlipAngle
                          ? wheel.brakingTorque * direction
                          : angleSize * direction * kInverseBrakeSlipAngle * wheel.brakingTorque;
        const float appliedTorque = brake + wheel.torque;
        const float loadTorque = (dot(arm.force - hub.force, armLever.tangent) + outsideTorque) + wheel.torque;
        if (std::fabs(loadTorque) > wheel.brakingTorque)
            wheel.brakeAngle = minimum(angleSize, kBrakeSlipAngle) * direction;

        const Vector3 reaction = armLever.tangent * (armLever.inverseSquaredRadius * appliedTorque);
        arm.force -= reaction;
        hub.force += reaction;

        const float nodeTorque = share * appliedTorque;
        for (std::size_t i = 0; i < levers.size(); ++i)
            nodes_[wheel.nodes[i]].force += levers[i].tangent * (levers[i].inverseSquaredRadius * nodeTorque);
        wheel.lastTorque = nodeTorque;
    }
}

}
