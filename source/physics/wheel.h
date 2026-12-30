#pragma once

#include "physics/node.h"

#include <vector>

namespace beamng {

constexpr int kMaxWheels = 40;

struct Wheel {
    int node1 = kNoNode;
    int node2 = kNoNode;
    int armNode = kNoNode;
    int hubNode = kNoNode;
    std::vector<int> nodes;

    float angularVelocity = 0.0f;
    float brakeAngle = 0.0f;
    float torque = 0.0f;
    float brakingTorque = 0.0f;
    float lastTorque = 0.0f;
};

}
