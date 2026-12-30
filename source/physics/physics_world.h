#pragma once

#include "physics/beam_object.h"
#include "physics/node_broadphase.h"
#include "physics/static_collision.h"
#include "physics/terrain.h"

#include <memory>
#include <vector>

namespace beamng {

struct MediumSample {
    float density = kAirDensity;
    float surfaceHeight = 0.0f;
};

class MediumSource {
public:
    virtual ~MediumSource() = default;
    virtual MediumSample sampleMedium(const Vector3& position) const = 0;
};

class PhysicsWorld {
public:
    explicit PhysicsWorld(const SimulationSettings& settings);

    void insertObject(int index, std::unique_ptr<BeamObject> object);
    void removeObject(int index);
    int objectCount() const { return static_cast<int>(objects_.size()); }
    BeamObject& object(int index) { return *objects_[index]; }

    int addGroundModel(const GroundModel& model);
    void clearGroundModels();
    void setTimeScale(float scale);
    float timeScale() const { return stepsPerSecond_ * settings_.timeStep; }
    void setGravity(float gravity) { settings_.gravity = gravity; }
    const SimulationSettings& settings() const { return settings_; }
    void setStaticSurface(const SurfaceMaterial& surface) { staticSurface_ = surface; }
    void setMediumSource(const MediumSource* source) { mediumSource_ = source; }

    Terrain& terrain() { return terrain_; }
    StaticCollision& staticCollision() { return staticCollision_; }

    void setPaused(bool paused) { paused_ = paused; }
    bool paused() const { return paused_; }

    int update(float frameTime);
    float unsimulatedTime() const { return remainingTime_ * timeScale(); }
    void step(float timeStep, bool lastStep);

private:
    void updateMedium(BeamObject& object) const;

    SimulationSettings settings_;
    float stepsPerSecond_ = 2000.0f;
    std::vector<std::unique_ptr<BeamObject>> objects_;
    std::vector<BeamObject*> objectPointers_;
    std::vector<GroundModel> groundModels_;
    SurfaceMaterial staticSurface_;
    const MediumSource* mediumSource_ = nullptr;
    Terrain terrain_;
    StaticCollision staticCollision_;
    NodeBroadphase broadphase_;
    float remainingTime_ = 0.0f;
    int mediumObject_ = 0;
    bool paused_ = false;
};

}
