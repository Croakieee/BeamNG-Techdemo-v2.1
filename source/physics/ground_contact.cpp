#include "physics/beam_object.h"

#include "physics/fast_math.h"

#include <cmath>

namespace beamng {

namespace {

constexpr float kStaticCheckDistanceSquared = 0.01f;
constexpr float kStaticCheckRange = 0.1f;
constexpr float kMaxPenetration = 1.0f;
constexpr float kSkidMarkSpacingSquared = 0.02f;
constexpr float kMinimumSkidMarkOpacity = 0.4f;
constexpr int kTireMaterial = 4;

}

void BeamObject::applyGroundForces(const Terrain& terrain, const StaticCollision& staticCollision,
                                   const std::vector<GroundModel>& groundModels, const SurfaceMaterial& staticSurface, bool report)
{
    for (int id = 0; id < nodeCount(); ++id) {
        Node& node = nodes_[id];
        if (!node.collides)
            continue;

        if (lengthSquared(node.worldPosition - node.lastGroundCheck) > kStaticCheckDistanceSquared) {
            const StaticContact contact = staticCollision.test(node.worldPosition, kStaticCheckRange);
            if (!contact.nearSurface)
                node.lastGroundCheck = node.worldPosition;
            if (contact.touching) {
                applyGroundContact(id, contact.normal, groundModels[staticSurface.groundModel], staticSurface.layerDepth, 0.0f, report);
                continue;
            }
        }

        const float height = terrain.heightAt(node.worldPosition);
        if (height >= node.worldPosition.z) {
            const SurfaceMaterial surface = terrain.materialAt(node.worldPosition);
            applyGroundContact(id, terrain.normalAt(node.worldPosition), groundModels[surface.groundModel],
                               surface.layerDepth, height - node.worldPosition.z, report);
        }
    }
}

void BeamObject::applyGroundContact(int id, const Vector3& normal, const GroundModel& ground,
                                    float layerDepth, float penetration, bool report)
{
    if (!hasNode(id))
        return;
    const float perpendicularVelocity = dot(nodes_[id].velocity, normal);
    const float softDepth = layerDepth > 0.0f ? layerDepth : ground.defaultDepth;

    if (softDepth <= penetration)
        applySolidGround(id, normal, ground, perpendicularVelocity, penetration, report);
    else if (softDepth != 0.0f && penetration >= 0.0f)
        applyFluidGround(id, normal, ground, perpendicularVelocity, penetration, report);
}

void BeamObject::applySolidGround(int id, const Vector3& normal, const GroundModel& ground,
                                  float perpendicularVelocity, float penetration, bool report)
{
    Node& node = nodes_[id];
    const float pushingForce = dot(node.force, normal);
    const float stoppingForce = (minimum(penetration, kMaxPenetration) - perpendicularVelocity) * node.massOverTimeStep;
    const float normalForce = stoppingForce - pushingForce;
    if (normalForce < 0.0f)
        return;

    const Vector3 slip = node.velocity - normal * perpendicularVelocity;
    const float gripForce = ground.strength * normalForce * node.frictionCoefficient;
    const float staticLimit = ground.staticFrictionCoefficient * gripForce;
    const Vector3 holdingForce = (node.force - normal * pushingForce) + slip * node.massOverTimeStep;

    float slipVelocity = 0.0f;
    float slipForce = 0.0f;

    if (staticLimit * staticLimit <= lengthSquared(holdingForce)) {
        const float slipSpeedSquared = lengthSquared(slip);
        const float slipSpeed = std::sqrt(slipSpeedSquared);
        const float stribeckRatio = (1.0f / ground.stribeckVelocity) * slipSpeed;
        const float stribeck = fastExp(-(stribeckRatio * stribeckRatio));
        const float friction = (ground.staticFrictionCoefficient - ground.slidingFrictionCoefficient) * stribeck
                             + ground.slidingFrictionCoefficient;
        const float slidingDrag = friction * gripForce / (slipSpeed + kTiny) + ground.hydrodynamicFriction;
        const float stoppingDrag = maximum(dot(node.force, slip) / (slipSpeedSquared + kTiny) + node.massOverTimeStep, 0.0f);

        float drag = stoppingDrag;
        if (slidingDrag < stoppingDrag) {
            drag = slidingDrag;
            slipVelocity = slipSpeed;
            slipForce = slidingDrag * slipSpeed;
        }
        node.force = (normal * normalForce + node.force) - slip * drag;
    } else {
        node.force = normal * stoppingForce - slip * node.massOverTimeStep;
    }

    if (node.mediumDensity > kAirDensity)
        return;
    if (slipVelocity > skidMarkThreshold_ && ground.skidMarks && node.material == kTireMaterial)
        leaveSkidMark(id, normal);
    if (report)
        reportContact(id, normal, ground, perpendicularVelocity, slipVelocity, slipForce, 0.0f, -normalForce);
}

void BeamObject::applyFluidGround(int id, const Vector3& normal, const GroundModel& ground,
                                  float perpendicularVelocity, float penetration, bool report)
{
    Node& node = nodes_[id];
    const Vector3 velocity = node.velocity;
    const float speedSquared = lengthSquared(velocity);
    const float viscosity = ground.flowConsistencyIndex
                          * fastPow(speedSquared, (ground.flowBehaviorIndex - 1.0f) * 0.5f);

    const float stoppingDrag = maximum(node.massOverTimeStep + dot(node.force, velocity) / speedSquared, 0.0f);
    const float drag = -minimum(node.dragCoefficient * viscosity, stoppingDrag);
    Vector3 flowForce = velocity * drag;

    if (ground.dragAnisotropy > 0.0f && perpendicularVelocity > 0.0f) {
        const float adhesionSquared = ground.adhesionVelocity * ground.adhesionVelocity;
        const float adhesion = speedSquared <= adhesionSquared ? speedSquared / adhesionSquared : 1.0f;
        const float suction = viscosity * perpendicularVelocity * ground.dragAnisotropy * adhesion;
        flowForce = normal * suction + flowForce;
    }
    node.force += flowForce;

    float buoyancy = ground.fluidDensity * penetration * -settings_.gravity * node.buoyancyVolume;
    if (ground.flowBehaviorIndex != 1.0f && perpendicularVelocity >= 0.0f) {
        const float pushingForce = dot(normal, node.force);
        if (pushingForce < 0.0f)
            buoyancy = minimum(buoyancy, -pushingForce);
    }
    node.force = normal * buoyancy + node.force;

    if (report && perpendicularVelocity >= 0.0f) {
        const float flowSquared = lengthSquared(flowForce);
        const float speed = 1.0f / std::sqrt(speedSquared + kTiny) * speedSquared;
        const float flow = 1.0f / std::sqrt(flowSquared + kTiny) * flowSquared;
        reportContact(id, normal, ground, perpendicularVelocity, speed, flow, penetration, 0.0f);
    }
}

void BeamObject::leaveSkidMark(int id, const Vector3& normal)
{
    if (!listener_)
        return;
    Node& node = nodes_[id];
    Vector3 position = node.worldPosition;
    float opacity = 1.0f;

    if (hasNode(node.pairedNode)) {
        const Vector3 across = nodes_[node.pairedNode].position - node.position;
        const float tilt = dot(normal, across) * (1.0f / std::sqrt(lengthSquared(across) + kTiny));
        opacity = maximum(1.0f - std::fabs(tilt), kMinimumSkidMarkOpacity);
        position += across * (0.5f - tilt * 0.5f);
    }

    if (lengthSquared(node.lastSkidMark - position) > kSkidMarkSpacingSquared) {
        listener_->onSkidMark({position, normal, opacity});
        node.lastSkidMark = position;
    }
}

void BeamObject::reportContact(int id, const Vector3& normal, const GroundModel& ground,
                               float perpendicularVelocity, float slipVelocity, float slipForce,
                               float depth, float normalForce)
{
    if (!listener_)
        return;
    const Node& node = nodes_[id];
    GroundContact contact;
    contact.node = id;
    contact.nodeMaterial = node.material;
    contact.groundCollisionType = ground.collisionType;
    contact.position = node.worldPosition;
    contact.normal = normal;
    contact.velocity = node.velocity;
    contact.perpendicularVelocity = perpendicularVelocity;
    contact.slipVelocity = slipVelocity;
    contact.slipForce = slipForce;
    contact.depth = depth;
    contact.normalForce = normalForce;
    listener_->onGroundContact(contact);
}

}
