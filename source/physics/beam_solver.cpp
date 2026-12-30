#include "physics/beam_object.h"

#include "physics/fast_math.h"

#include <cmath>

namespace beamng {

namespace {

constexpr float kMinimumBeamLength = 0.01f;
constexpr float kDeformRelaxation = 0.5f;

struct SpringDamp {
    float spring;
    float damp;
};

SpringDamp boundedCoefficients(const Beam& beam, float extension, float closingSpeed)
{
    const BoundedBeam& bounded = beam.bounded;
    const bool rebounding = closingSpeed < 0.0f;
    const float slowDamp = rebounding ? bounded.reboundDamp : bounded.compressionDamp;
    const float fastDamp = rebounding ? bounded.fastReboundDamp : bounded.fastCompressionDamp;
    const float speed = std::fabs(closingSpeed);
    const float split = bounded.dampVelocitySplit;

    SpringDamp result{beam.spring, slowDamp};
    if (speed > split)
        result.damp = ((speed - split) * fastDamp + slowDamp * split) / speed;

    const float longLimit = beam.restLength * bounded.longBound;
    const float shortLimit = -(bounded.shortBound * beam.restLength);
    float overshoot = 0.0f;
    if (extension > longLimit)
        overshoot = extension - longLimit;
    else if (shortLimit > extension)
        overshoot = shortLimit - extension;
    else
        return result;

    result.spring = (bounded.limitSpring - result.spring) * overshoot + result.spring;
    result.damp = result.damp + (bounded.limitDamp - result.damp) * overshoot;
    return result;
}

float pressureForce(const PressuredBeam& pressured, float length)
{
    return pressured.pressureWork / (pressured.volumeCoefficient * length + pressured.fixedVolumeLength)
         - pressured.atmosphericForce;
}

}

void BeamObject::integrateNodes(float timeStep)
{
    if (timeStep == 0.0f) {
        for (Node& node : nodes_)
            node.force = {0.0f, 0.0f, node.weight};
        return;
    }

    for (Node& node : nodes_) {
        node.velocity = node.force * node.timeStepOverMass + node.velocity;
        node.position = node.position + node.velocity * timeStep;
        node.worldPosition = node.position + origin_;
        node.force = {0.0f, 0.0f, node.weight};
    }
}

void BeamObject::applyBeamForces()
{
    for (int id = 0; id < beamCount(); ++id) {
        const Beam& beam = beams_[id];
        const BeamType type = beam.type;
        if (type == BeamType::Broken)
            continue;

        Node& node1 = nodes_[beam.node1];
        Node& node2 = nodes_[beam.node2];
        const Vector3 direction = node1.position - node2.position;
        const float currentLength = length(direction);
        const float inverseLength = 1.0f / (currentLength + kTiny);
        const float extension = currentLength - beam.restLength;
        const float closingSpeed = dot(node2.velocity - node1.velocity, direction) * inverseLength;

        SpringDamp coefficients{beam.spring, beam.damp};
        float force = 0.0f;

        if (type == BeamType::Pressured) {
            force = pressureForce(beam.pressured, currentLength);
            if (extension >= 0.0f)
                force = (coefficients.damp * closingSpeed - coefficients.spring * extension) + force;
        } else {
            if (type == BeamType::Anisotropic && extension > 0.0f) {
                coefficients = {beam.anisotropic.expansionSpring, beam.anisotropic.expansionDamp};
                if (extension > beam.anisotropic.longBoundLength) {
                    breakBeam(id);
                    coefficients = {0.0f, 0.0f};
                }
            } else if (type == BeamType::Bounded) {
                coefficients = boundedCoefficients(beam, extension, closingSpeed);
            }
            force = coefficients.damp * closingSpeed - coefficients.spring * extension;
        }

        if (std::fabs(force) > beam.yieldForce)
            force = deformBeam(id, force, coefficients.spring, currentLength, extension);

        const Vector3 nodeForce = direction * (force * inverseLength);
        node1.force += nodeForce;
        node2.force -= nodeForce;
    }
}

float BeamObject::deformBeam(int id, float force, float spring, float length, float extension)
{
    Beam& beam = beams_[id];
    float magnitude = std::fabs(force);

    if (spring != 0.0f) {
        if (force > beam.compressionDeformForce && extension < 0.0f) {
            const float oldLength = beam.restLength;
            const float newLength = oldLength + (beam.compressionDeformForce / spring + extension);
            if (newLength >= kMinimumBeamLength) {
                beam.restLength = newLength;
                force = force - (force - beam.compressionDeformForce) * kDeformRelaxation;
                magnitude = force;
                if (newLength > 0.0f && oldLength > newLength)
                    beam.compressionDeformForce = (oldLength / newLength) * beam.compressionDeformForce;
                beam.yieldForce = minimum(beam.strength,
                                          minimum(beam.compressionDeformForce, -beam.expansionDeformForce));
                reportDeformation(id);
            }
        } else if (beam.expansionDeformForce > force && extension > 0.0f) {
            const float oldLength = beam.restLength;
            const float stretch = beam.expansionDeformForce / spring + extension;
            const float newLength = oldLength + stretch;
            beam.restLength = newLength;
            force = force - (force - beam.expansionDeformForce) * kDeformRelaxation;
            magnitude = -force;
            if (oldLength > 0.0f && newLength > oldLength)
                beam.expansionDeformForce = (newLength / oldLength) * beam.expansionDeformForce;
            beam.strength = beam.strength - stretch * spring;
            beam.yieldForce = minimum(beam.strength,
                                      minimum(beam.compressionDeformForce, -beam.expansionDeformForce));
            if (beam.type == BeamType::Pressured)
                beam.yieldForce = minimum(beam.pressured.maxForce, beam.yieldForce);
            reportDeformation(id);
        }
    }

    const bool compressedByPressure = beam.type == BeamType::Pressured && beam.referenceLength > length;
    const float breakingForce = compressedByPressure ? beam.pressured.maxForce : beam.strength;
    if (magnitude > breakingForce) {
        breakBeam(id);
        return 0.0f;
    }
    return force;
}

void BeamObject::reportDeformation(int id)
{
    Beam& beam = beams_[id];
    const float ratio = std::fabs(beam.restLength - beam.lastTriggerLength) / beam.lastTriggerLength;
    if (ratio > beam.deformationTriggerRatio) {
        beam.lastTriggerLength = beam.restLength;
        if (listener_)
            listener_->onBeamDeformed(id, ratio);
    }
}

void BeamObject::breakBeam(int id)
{
    if (!hasBeam(id) || beams_[id].type == BeamType::Broken)
        return;
    Beam& beam = beams_[id];
    beam.type = BeamType::Broken;

    const float currentLength = length(nodes_[beam.node1].position - nodes_[beam.node2].position);
    const float extension = beam.restLength - currentLength;
    const float energy = beam.spring * 0.5f * extension * extension;
    if (listener_)
        listener_->onBeamBroken(id, energy);
}

}
