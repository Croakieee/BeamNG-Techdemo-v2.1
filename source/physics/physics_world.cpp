#include "physics/physics_world.h"

#include "physics/fast_math.h"

#include <cmath>
#include <utility>

namespace beamng {

namespace {

constexpr int kMaxStepsPerFrame = 80;
constexpr float kSeaLevelTemperature = 288.15f;
constexpr float kTemperatureLapse = 0.0065f;
constexpr float kPressureHeightFactor = -0.00011855832f;

float airDensityFactor(float altitude)
{
    const float height = maximum(altitude, 0.0f);
    const float temperature = maximum(kSeaLevelTemperature - height * kTemperatureLapse, 1.0f);
    return fastExp(height * kPressureHeightFactor) * kSeaLevelTemperature / temperature;
}

}

PhysicsWorld::PhysicsWorld(const SimulationSettings& settings)
    : settings_(settings), stepsPerSecond_(1.0f / settings.timeStep)
{
}

void PhysicsWorld::insertObject(int index, std::unique_ptr<BeamObject> object)
{
    objectPointers_.insert(objectPointers_.begin() + index, object.get());
    objects_.insert(objects_.begin() + index, std::move(object));
}

void PhysicsWorld::removeObject(int index)
{
    objects_.erase(objects_.begin() + index);
    objectPointers_.erase(objectPointers_.begin() + index);
}

int PhysicsWorld::addGroundModel(const GroundModel& model)
{
    groundModels_.push_back(model);
    return static_cast<int>(groundModels_.size()) - 1;
}

void PhysicsWorld::clearGroundModels()
{
    groundModels_.clear();
}

void PhysicsWorld::updateMedium(BeamObject& object) const
{
    const float factor = airDensityFactor(object.referencePosition().z);
    for (int id = 0; id < object.nodeCount(); ++id) {
        Node& node = object.node(id);
        const MediumSample sample = mediumSource_ ? mediumSource_->sampleMedium(node.worldPosition) : MediumSample{};
        node.mediumDensity = sample.density < kWaterDensityThreshold ? sample.density * factor : sample.density;
        node.mediumSurfaceHeight = sample.surfaceHeight;
    }
}

void PhysicsWorld::setTimeScale(float scale)
{
    stepsPerSecond_ = std::floor(std::fabs(scale) / settings_.timeStep + 0.5f);
}

int PhysicsWorld::update(float frameTime)
{
    if (objects_.empty())
        return 0;
    if (groundModels_.empty())
        groundModels_.emplace_back();

    if (!paused_)
        remainingTime_ += frameTime;
    int steps = static_cast<int>(remainingTime_ * stepsPerSecond_);
    if (stepsPerSecond_ > 0.0f)
        remainingTime_ -= static_cast<float>(steps) / stepsPerSecond_;
    else
        remainingTime_ = 0.0f;
    if (steps > kMaxStepsPerFrame)
        steps = kMaxStepsPerFrame;

    mediumObject_ = (mediumObject_ + 1) % objectCount();
    if (objects_[mediumObject_]->loaded())
        updateMedium(*objects_[mediumObject_]);

    const float simulatedTime = static_cast<float>(steps) * settings_.timeStep;
    for (const auto& object : objects_) {
        if (object->loaded())
            object->moveOriginToReference();
        if (BeamObjectListener* listener = object->listener())
            listener->onFrame(simulatedTime);
    }

    for (int i = 0; i < steps; ++i)
        step(settings_.timeStep, i == steps - 1);
    return steps;
}

void PhysicsWorld::step(float timeStep, bool lastStep)
{
    broadphase_.clear();
    for (int index = 0; index < objectCount(); ++index) {
        BeamObject& object = *objects_[index];
        if (!object.loaded())
            continue;
        object.integrateNodes(timeStep);
        for (int id = 0; id < object.nodeCount(); ++id) {
            if (object.node(id).collides && (object.node(id).selfCollides || objectCount() > 1))
                broadphase_.add({index, id}, object.node(id).worldPosition);
        }
    }
    broadphase_.build();

    for (int index = 0; index < objectCount(); ++index) {
        BeamObject& object = *objects_[index];
        if (!object.loaded())
            continue;
        if (lastStep)
            object.recenterNodes();
        object.applyBeamForces();
        object.applySlidenodeForces();
        object.applyTriangleForces();
        object.applyWheelForces(timeStep);
        object.applyGroundForces(terrain_, staticCollision_, groundModels_, staticSurface_, lastStep);
        if (BeamObjectListener* listener = object.listener())
            listener->onPhysicsStep(timeStep);
    }
    for (int index = 0; index < objectCount(); ++index)
        objects_[index]->findTriangleContacts(index, objectPointers_, broadphase_, groundModels_);
    for (const auto& object : objects_)
        object->resolveOutsideContacts(objectPointers_, groundModels_, lastStep);
}

}
