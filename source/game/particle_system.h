#pragma once

#include "torque/interpreter.h"
#include "vehicle/vehicle.h"
#include "world/material_library.h"

#include <array>
#include <map>
#include <random>
#include <string>
#include <vector>

namespace beamng {

struct ParticleLook {
    std::string texture;
    std::array<Color4, 4> colors;
    std::array<float, 4> sizes{};
    std::array<float, 4> times{};
    float drag = 0.0f;
    float gravity = 0.0f;
    float inheritedVelocity = 0.0f;
    float acceleration = 0.0f;
    float lifetime = 1.0f;
    float lifetimeVariance = 0.0f;
    float softness = 1.0f;
    float spinSpeed = 0.0f;
    float spinMinimum = 0.0f;
    float spinMaximum = 0.0f;
};

struct ParticleEmitter {
    ParticleLook look;
    bool additive = false;
    bool oriented = false;
    float ejectionVelocity = 0.0f;
    float velocityVariance = 0.0f;
    float ejectionOffset = 0.0f;
    float maximumAngle = 0.0f;
};

struct Particle {
    const ParticleEmitter* emitter = nullptr;
    Vector3 position;
    Vector3 velocity;
    float age = 0.0f;
    float lifetime = 1.0f;
    float spin = 0.0f;

    float size() const;
    Color4 color() const;
};

class ParticleSystem {
public:
    void load(const torque::Interpreter& scripts);
    void emit(const ParticleBurst& burst);
    void update(float frameTime);
    void clear() { particles_.clear(); }
    const std::vector<Particle>& particles() const { return particles_; }

private:
    float random(float low, float high);

    std::map<int, ParticleEmitter> emitters_;
    std::vector<Particle> particles_;
    std::minstd_rand generator_;
};

}
