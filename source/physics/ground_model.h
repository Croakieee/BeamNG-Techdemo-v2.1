#pragma once

namespace beamng {

struct GroundModel {
    float adhesionVelocity = 0.0f;
    float defaultDepth = 0.0f;
    float staticFrictionCoefficient = 0.0f;
    float slidingFrictionCoefficient = 0.0f;
    float hydrodynamicFriction = 0.0f;
    float stribeckVelocity = 1.0f;
    float strength = 1.0f;
    int collisionType = 0;
    float fluidDensity = 0.0f;
    float flowConsistencyIndex = 0.0f;
    float flowBehaviorIndex = 0.0f;
    float dragAnisotropy = 0.0f;
    bool skidMarks = false;
};

}
