#pragma once

#include <limits>

namespace beamng {

constexpr int kMaxBeams = 10000;
constexpr float kAtmosphericPressure = 101325.0f;
constexpr float kUnlimited = std::numeric_limits<float>::max();

enum class BeamType {
    Normal = 0,
    Anisotropic = 1,
    Bounded = 2,
    Pressured = 3,
    Broken = 4,
};

struct AnisotropicBeam {
    float longBoundLength = 0.0f;
    float expansionSpring = 0.0f;
    float expansionDamp = 0.0f;
};

struct BoundedBeam {
    float longBound = 1.0f;
    float shortBound = 1.0f;
    float limitSpring = 0.0f;
    float limitDamp = 0.0f;
    float compressionDamp = 0.0f;
    float reboundDamp = 0.0f;
    float fastCompressionDamp = 0.0f;
    float fastReboundDamp = 0.0f;
    float dampVelocitySplit = 0.0f;
};

struct PressuredBeam {
    float volumeCoefficient = 1.0f;
    float pressureWork = 0.0f;
    float fixedVolumeLength = 0.0f;
    float atmosphericForce = 0.0f;
    float surface = 1.0f;
    float maxForce = 0.0f;
    float initialPressure = 0.0f;
    float initialPressureWork = 0.0f;
    float initialMaxForce = 0.0f;
};

struct Beam {
    int node1 = 0;
    int node2 = 0;
    BeamType type = BeamType::Normal;

    float restLength = 0.0f;
    float spring = 0.0f;
    float damp = 0.0f;
    float yieldForce = 0.0f;

    float strength = 0.0f;
    float compressionDeformForce = 0.0f;
    float expansionDeformForce = 0.0f;
    float deformationTriggerRatio = kUnlimited;
    float referenceLength = 0.0f;
    float lastTriggerLength = 0.0f;

    AnisotropicBeam anisotropic;
    BoundedBeam bounded;
    PressuredBeam pressured;

    BeamType initialType = BeamType::Normal;
    float initialRestLength = 0.0f;
    float initialDamp = 0.0f;
    float initialExpansionDamp = 0.0f;
    float initialStrength = 0.0f;
    float initialYieldForce = 0.0f;
    float initialCompressionDeformForce = 0.0f;
    float initialExpansionDeformForce = 0.0f;
    float initialDeformationTriggerRatio = kUnlimited;
};

struct BeamDescription {
    int node1 = 0;
    int node2 = 0;
    float strength = kUnlimited;
    float spring = 0.0f;
    float damp = 0.0f;
    float deform = 0.0f;
    float precompression = 1.0f;
};

struct BoundedBeamDescription {
    float longBound = 1.0f;
    float shortBound = 1.0f;
    float limitSpring = 1.0f;
    float limitDamp = 1.0f;
    float reboundDamp = 0.0f;
    float fastDamp = 0.0f;
    float fastReboundDamp = 0.0f;
    float dampVelocitySplit = kUnlimited;
};

}
