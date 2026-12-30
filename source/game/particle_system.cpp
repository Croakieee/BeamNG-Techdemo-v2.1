#include "game/particle_system.h"

#include <algorithm>
#include <cmath>

namespace beamng {

namespace {

constexpr std::size_t kMaxParticles = 4000;
constexpr float kGravity = -9.81f;
constexpr float kDegrees = 3.1415927f / 180.0f;
constexpr const char* kEmitterPrefix = "bngp_";

ParticleLook readLook(const torque::SimObject& object)
{
    ParticleLook look;
    look.texture = resolveTexture(object.get("textureName"), {});
    for (std::size_t i = 0; i < look.colors.size(); ++i) {
        const std::string index = std::to_string(i);
        look.colors[i] = toColor(object.get("colors" + index), {});
        look.sizes[i] = object.number("sizes" + index, 1.0f);
        look.times[i] = object.number("times" + index, i == 0 ? 0.0f : 1.0f);
    }
    look.drag = object.number("dragCoefficient", 0.0f);
    look.gravity = object.number("gravityCoefficient", 0.0f);
    look.inheritedVelocity = object.number("inheritedVelFactor", 0.0f);
    look.acceleration = object.number("constantAcceleration", 0.0f);
    look.lifetime = object.number("lifetimeMS", 1000.0f) * 0.001f;
    look.softness = object.number("softnessDistance", 1.0f);
    look.lifetimeVariance = object.number("lifetimeVarianceMS", 0.0f) * 0.001f;
    look.spinSpeed = object.number("spinSpeed", 1.0f);
    look.spinMinimum = object.number("spinRandomMin", 0.0f);
    look.spinMaximum = object.number("spinRandomMax", 0.0f);
    return look;
}

struct KeyPosition {
    std::size_t index = 0;
    float fraction = 0.0f;
};

KeyPosition locateKey(const std::array<float, 4>& times, float moment)
{
    for (std::size_t i = 1; i < times.size(); ++i) {
        if (times[i] >= moment) {
            const float span = times[i] - times[i - 1];
            return {i - 1, span > 0.0f ? std::clamp((moment - times[i - 1]) / span, 0.0f, 1.0f) : 0.0f};
        }
    }
    return {times.size() - 2, 1.0f};
}

float mix(float a, float b, float t)
{
    return a + (b - a) * t;
}

}

float Particle::size() const
{
    const KeyPosition key = locateKey(emitter->look.times, age / lifetime);
    return mix(emitter->look.sizes[key.index], emitter->look.sizes[key.index + 1], key.fraction);
}

Color4 Particle::color() const
{
    const KeyPosition key = locateKey(emitter->look.times, age / lifetime);
    const Color4& a = emitter->look.colors[key.index];
    const Color4& b = emitter->look.colors[key.index + 1];
    return {mix(a.r, b.r, key.fraction), mix(a.g, b.g, key.fraction), mix(a.b, b.b, key.fraction), mix(a.a, b.a, key.fraction)};
}

float ParticleSystem::random(float low, float high)
{
    return low < high ? std::uniform_real_distribution<float>(low, high)(generator_) : low;
}

void ParticleSystem::load(const torque::Interpreter& scripts)
{
    particles_.clear();
    emitters_.clear();
    for (const torque::ObjectPointer& object : scripts.objectsOfClass("ParticleEmitterData")) {
        const std::string name = torque::lowerCase(object->name());
        if (name.compare(0, 5, kEmitterPrefix) != 0)
            continue;
        const torque::ObjectPointer look = scripts.findObject(torque::splitWords(object->get("particles") + " none").front());
        if (!look)
            continue;
        ParticleEmitter& emitter = emitters_[static_cast<int>(torque::toNumber(name.substr(5)))];
        emitter.look = readLook(*look);
        emitter.additive = torque::sameText(object->get("blendStyle"), "ADDITIVE");
        emitter.oriented = object->flag("orientParticles", false);
        emitter.ejectionVelocity = object->number("ejectionVelocity", 0.0f);
        emitter.velocityVariance = object->number("velocityVariance", 0.0f);
        emitter.ejectionOffset = object->number("ejectionOffset", 0.0f);
        emitter.maximumAngle = object->number("thetaMax", 0.0f) * kDegrees;
    }
}

void ParticleSystem::emit(const ParticleBurst& burst)
{
    const auto found = emitters_.find(burst.type);
    if (found == emitters_.end())
        return;
    const ParticleEmitter& emitter = found->second;
    for (int i = 0; i < burst.count && particles_.size() < kMaxParticles; ++i) {
        const float theta = random(0.0f, emitter.maximumAngle);
        const float phi = random(0.0f, 360.0f * kDegrees);
        const Matrix3 frame = orientationFrom(normalized(burst.normal));
        const Vector3 direction = frame * Vector3{std::sin(theta) * std::cos(phi), std::cos(theta), std::sin(theta) * std::sin(phi)};
        Particle particle;
        particle.emitter = &emitter;
        const float half = burst.width * 0.5f;
        particle.position = burst.position + direction * emitter.ejectionOffset + Vector3{random(-half, half), random(-half, half), 0.0f};
        particle.velocity = direction * (emitter.ejectionVelocity + random(-emitter.velocityVariance, emitter.velocityVariance))
                          + burst.velocity * emitter.look.inheritedVelocity;
        particle.lifetime = std::fmax(emitter.look.lifetime + random(-emitter.look.lifetimeVariance, emitter.look.lifetimeVariance), 0.05f);
        particle.spin = random(emitter.look.spinMinimum, emitter.look.spinMaximum) * kDegrees;
        particles_.push_back(particle);
    }
}

void ParticleSystem::update(float frameTime)
{
    for (Particle& particle : particles_) {
        const ParticleLook& look = particle.emitter->look;
        particle.age += frameTime;
        particle.velocity = particle.velocity * std::fmax(1.0f - look.drag * frameTime, 0.0f)
                          + Vector3{0.0f, 0.0f, kGravity * look.gravity * frameTime};
        particle.position = particle.position + particle.velocity * frameTime;
        particle.spin += look.spinSpeed * frameTime;
    }
    particles_.erase(std::remove_if(particles_.begin(), particles_.end(), [](const Particle& p) { return p.age >= p.lifetime; }), particles_.end());
}

}
