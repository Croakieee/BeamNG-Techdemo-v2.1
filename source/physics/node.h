#pragma once

#include "physics/vector3.h"

#include <limits>

namespace beamng {

constexpr int kMaxNodes = 2000;
constexpr int kNoNode = -1;
constexpr int kNoCollisionGroup = -1;
constexpr int kNoWheel = 40;
constexpr float kAirDensity = 1.2f;
constexpr float kWaterDensityThreshold = 578.0f;

struct Node {
    Vector3 worldPosition;
    Vector3 position;
    Vector3 velocity;
    Vector3 force;
    Vector3 lastGroundCheck{std::numeric_limits<float>::max(),
                            std::numeric_limits<float>::max(),
                            std::numeric_limits<float>::max()};
    float timeStepOverMass = 0.0f;
    float weight = 0.0f;
    int collisionGroup = 0;
    int type = 0;
    bool collides = false;

    float massOverTimeStep = 0.0f;
    float mediumDensity = kAirDensity;
    float buoyancyVolume = 0.1f;
    float dragCoefficient = 0.1f;
    float frictionCoefficient = 1.0f;
    int material = 0;
    int pairedNode = kNoNode;
    Vector3 lastSkidMark;
    Vector3 initialPosition;
    float mass = 0.0f;
    float mediumSurfaceHeight = 0.0f;
    int wheel = kNoWheel;
    bool selfCollides = false;
};

struct NodeDescription {
    Vector3 position;
    float mass = 1.0f;
    int type = 0;
    float frictionCoefficient = 1.0f;
    int firstGroup = kNoCollisionGroup;
    bool selfCollision = false;
    bool collision = true;
};

}
