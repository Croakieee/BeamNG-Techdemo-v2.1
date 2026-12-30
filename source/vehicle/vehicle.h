#pragma once

#include "engine/game_host.h"
#include "physics/beam_object.h"
#include "scripting/lua_state.h"
#include "vehicle/debug_drawer.h"
#include "vehicle/flex_mesh.h"
#include "vehicle/mesh_container.h"
#include "vehicle/prop.h"
#include "vehicle/vehicle_camera.h"

#include <memory>
#include <string>
#include <vector>

namespace beamng {

class BeamEngine;

constexpr int kResetPhysics = 1;
constexpr int kResetCompletely = 2;

struct ParticleData {
    int node = 0;
    Vector3 position;
    Vector3 normal;
    Vector3 nodeVelocity;
    float perpendicularVelocity = 0.0f;
    float slipVelocity = 0.0f;
    float slipForce = 0.0f;
    float normalForce = 0.0f;
    float depth = 0.0f;
    int materialId1 = 0;
    int materialId2 = 0;
    int particleType = -1;
    float width = 0.0f;
    int count = 0;
};

struct ParticleBurst {
    int type = 0;
    Vector3 position;
    Vector3 normal;
    Vector3 velocity;
    float width = 0.0f;
    int count = 0;
};

class Vehicle final : public BeamObjectListener {
public:
    Vehicle(BeamEngine& engine, BeamObject& body, int slot, int number, std::string directory);
    ~Vehicle() override;

    bool load();
    void place(const Vector3& position, const Quaternion& rotation);
    void queueLuaCommand(const std::string& command);
    void runCommands();
    void requestReset(int flags) { resetFlags_ |= flags; }
    void setActivationMode(int mode) { activationMode = mode; }
    void setPersistentData(const std::string& data) { persistentData_ = data; }
    const std::string& persistentData() const { return persistentData_; }

    void updateVisuals();
    void setUnsimulatedTime(float time) { drawnShift_ = body_.node(body_.referenceNodes().reference).velocity * time; }
    const Vector3& drawnShift() const { return drawnShift_; }
    Vector3 drawnOrigin() const { return body_.origin() + drawnShift_; }

    int setFlexMesh(const std::string& mesh);
    int setProp(const std::string& mesh);
    FlexMesh* flexMesh(int id) { return id >= 0 && id < flexMeshCount() ? flexMeshes_[static_cast<std::size_t>(id)].get() : nullptr; }
    Prop* prop(int id) { return id >= 0 && id < propCount() ? props_[static_cast<std::size_t>(id)].get() : nullptr; }
    int flexMeshCount() const { return static_cast<int>(flexMeshes_.size()); }
    int propCount() const { return static_cast<int>(props_.size()); }
    void breakMeshes(int beam);
    void finishLoading();

    void addParticle(const ParticleData& particle);
    void addParticleByNodes(int from, int towards, float speed, int type, float width, int count, bool relative);
    void attachSound(SoundSource* source, int node);
    void playSoundOnce(const std::string& profile, float volume, float pitch, int node);
    void executeJavaScript(const std::string& code, int level);

    BeamObject& body() { return body_; }
    const BeamObject& body() const { return body_; }
    VehicleCamera& camera() { return camera_; }
    int cameraMode() const { return camera_.mode(); }
    DebugDrawer& debugDrawer() { return debugDrawer_; }
    MeshContainer* meshes() { return meshes_.get(); }
    script::LuaState& lua() { return *lua_; }
    BeamEngine& engine() { return engine_; }
    int slot() const { return slot_; }
    void setSlot(int slot) { slot_ = slot; }
    int number() const { return number_; }
    const std::string& directory() const { return directory_; }
    std::vector<ParticleBurst> takeParticles();
    std::vector<SkidMark> takeSkidMarks();

    std::string name = "thePlayer";
    int activationMode = 0;
    float slipTireMarkThreshold = 2.0f;

private:
    void onBeamBroken(int beam, float energy) override;
    void onBeamDeformed(int beam, float ratio) override;
    void onGroundContact(const GroundContact& contact) override;
    void onSkidMark(const SkidMark& mark) override;
    void onFrame(float simulatedTime) override;
    void onPhysicsStep(float timeStep) override;

    void processRequests();
    void clear();
    void reset();
    void reportContacts();
    void moveSounds();

    Vector3 drawnShift_;

    struct AttachedSound {
        SoundSource* source = nullptr;
        int node = kNoNode;
    };

    BeamEngine& engine_;
    BeamObject& body_;
    int slot_ = 0;
    int number_ = 0;
    std::string directory_;
    std::shared_ptr<MeshContainer> meshes_;
    VehicleCamera camera_;
    DebugDrawer debugDrawer_;
    std::vector<std::unique_ptr<FlexMesh>> flexMeshes_;
    std::vector<std::unique_ptr<Prop>> props_;
    std::vector<std::string> commands_;
    std::vector<GroundContact> contacts_;
    std::vector<SkidMark> skidMarks_;
    std::vector<ParticleBurst> particles_;
    std::vector<AttachedSound> sounds_;
    std::string persistentData_;
    int resetFlags_ = 0;
    int reportedActivation_ = -1;

    std::unique_ptr<script::LuaState> lua_;
    script::LuaFunction graphicsStep_;
    script::LuaFunction graphicsStepLocal_;
    script::LuaFunction physicsStep_;
    script::LuaFunction beamBroken_;
    script::LuaFunction beamDeformed_;
    script::LuaFunction vehicleResetted_;
    script::LuaFunction vehicleDestroy_;
    script::LuaFunction particleEmitted_;
    script::LuaFunction activated_;
    script::LuaFunction debugDraw_;
};

}
