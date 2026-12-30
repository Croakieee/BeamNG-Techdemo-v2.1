#include "physics/beam_object.h"

#include "physics/fast_math.h"

#include <cmath>

namespace beamng {

namespace {

constexpr float kPressureShare = 0.16666667f;
constexpr float kAirPressureShare = 16887.5f;
constexpr float kWaterPressureShare = 1.6344417333602905f;
constexpr float kPressureHeightFactor = -0.00011855832f;
constexpr float kDragShare = 0.0833f;

float surroundingPressure(const PressureGroup& group, const Node& node)
{
    if (node.mediumDensity >= kWaterDensityThreshold) {
        const float depth = maximum(node.mediumSurfaceHeight - node.worldPosition.z, 0.0f);
        return group.waterPressure * node.mediumDensity * depth
             + fastExp(node.mediumSurfaceHeight * kPressureHeightFactor) * group.airPressure;
    }
    const float altitude = maximum(node.worldPosition.z, 0.0f);
    return fastExp(altitude * kPressureHeightFactor) * group.airPressure;
}

float pressureWork(float pressure, float doubleArea)
{
    return pressure * kPressureShare * doubleArea * std::sqrt(doubleArea);
}

}

bool BeamObject::hasPressureGroup(int id) const
{
    return id >= 0 && id < static_cast<int>(pressureGroups_.size());
}

int BeamObject::addTriangle(const TriangleDescription& description)
{
    if (!hasNode(description.node1) || !hasNode(description.node2) || !hasNode(description.node3))
        return -1;

    CollisionTriangle triangle;
    triangle.node1 = description.node1;
    triangle.node2 = description.node2;
    triangle.node3 = description.node3;
    triangle.dragCoefficient = description.dragCoefficient;
    triangle.pressureGroup = description.pressureGroup;
    triangle.groundModel = description.groundModel;
    triangle.state = description.state;
    triangle.initialState = description.state;
    triangles_.push_back(triangle);

    if (description.pressureGroup >= 0) {
        if (!hasPressureGroup(description.pressureGroup))
            pressureGroups_.resize(static_cast<std::size_t>(description.pressureGroup) + 1);
        PressureGroup& group = pressureGroups_[description.pressureGroup];
        const Vector3& corner = nodes_[triangle.node1].position;
        group.doubleArea += length(cross(nodes_[triangle.node2].position - corner, nodes_[triangle.node3].position - corner));
        group.initialDoubleArea = group.doubleArea;
        if (description.pressure < 0.0f) {
            group.initialPressure = 0.0f;
            group.airPressure = 0.0f;
            group.waterPressure = 0.0f;
            group.pressureWork = 0.0f;
        } else {
            group.initialPressure = description.pressure;
            group.airPressure = kAirPressureShare;
            group.waterPressure = kWaterPressureShare;
            group.pressureWork = pressureWork(description.pressure, group.doubleArea);
        }
    }
    return triangleCount() - 1;
}

void BeamObject::breakTriangle(int id)
{
    if (id >= 0 && id < triangleCount())
        triangles_[id].state = TriangleState::Broken;
}

void BeamObject::setGroupPressure(int id, float pressure)
{
    if (!hasPressureGroup(id))
        return;
    PressureGroup& group = pressureGroups_[id];
    group.pressureWork = maximum(pressureWork(pressure, group.doubleArea), 0.0f);
    group.airPressure = kAirPressureShare;
    group.waterPressure = kWaterPressureShare;
}

void BeamObject::deflatePressureGroup(int id)
{
    if (!hasPressureGroup(id))
        return;
    PressureGroup& group = pressureGroups_[id];
    group.pressure = 0.0f;
    group.airPressure = 0.0f;
    group.waterPressure = 0.0f;
    group.pressureWork = 0.0f;
}

void BeamObject::resetTriangles()
{
    for (CollisionTriangle& triangle : triangles_) {
        triangle.state = triangle.initialState;
        triangle.searchRange = 1;
        triangle.stepsUntilSearch = 0;
    }
    for (PressureGroup& group : pressureGroups_) {
        group.airPressure = kAirPressureShare;
        group.waterPressure = kWaterPressureShare;
        group.doubleArea = group.initialDoubleArea;
        group.pressureWork = std::sqrt(group.doubleArea) * group.doubleArea * group.initialPressure * kPressureShare;
    }
}

void BeamObject::applyTriangleForces()
{
    for (PressureGroup& group : pressureGroups_) {
        const float doubleArea = group.doubleArea;
        group.pressure = group.pressureWork * (1.0f / std::sqrt(doubleArea + kTiny)) / (doubleArea + kTiny);
        group.doubleArea = 0.0f;
    }

    for (CollisionTriangle& triangle : triangles_) {
        if (triangle.state == TriangleState::Broken)
            continue;

        Node* const corners[] = {&nodes_[triangle.node1], &nodes_[triangle.node2], &nodes_[triangle.node3]};
        const Vector3 areaNormal = cross(corners[1]->position - corners[0]->position,
                                         corners[2]->position - corners[0]->position);
        const float areaSquared = lengthSquared(areaNormal);
        triangle.inverseDoubleArea = 1.0f / std::sqrt(areaSquared + kTiny);

        if (triangle.pressureGroup >= 0) {
            PressureGroup& group = pressureGroups_[triangle.pressureGroup];
            group.doubleArea += areaSquared * triangle.inverseDoubleArea;
            for (Node* node : corners)
                node->force += areaNormal * (group.pressure - surroundingPressure(group, *node));
        }

        triangle.normal = areaNormal * triangle.inverseDoubleArea;
        const float drag = triangle.dragCoefficient * kDragShare;
        for (Node* node : corners) {
            const bool submerged = node->mediumDensity >= kWaterDensityThreshold;
            const Vector3 flow = node->velocity - (submerged ? waterFlow_ : wind_);
            const float normalSpeed = dot(flow, triangle.normal);
            const float resistance = node->mediumDensity * maximum(std::fabs(normalSpeed), 1.0f) * drag;
            node->force -= areaNormal * (normalSpeed * minimum(resistance, node->massOverTimeStep));
        }
    }
}

}
