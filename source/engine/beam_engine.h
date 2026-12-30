#pragma once

#include "engine/game_host.h"
#include "physics/physics_world.h"
#include "scripting/lua_state.h"
#include "vehicle/vehicle.h"

#include <map>
#include <memory>
#include <string>
#include <vector>

namespace beamng {

constexpr int kMaxVehicles = 8;

class BeamEngine {
public:
    explicit BeamEngine(GameHost& host);
    ~BeamEngine();

    bool initialize();
    void reloadSystemLua();
    void update(float frameTime);

    void setEnabled(bool enabled) { world_.setPaused(!enabled); }
    bool enabled() const { return !world_.paused(); }
    void setSimulationTimeScale(float scale);
    float simulationTimeScale() const { return world_.timeScale(); }

    Vehicle* spawnObject(const std::string& directory, const Vector3& position, const Quaternion& rotation);
    void reloadVehicle(int slot, const std::string& directory);
    void removeVehicle(int slot);
    void activateVehicle(int slot);
    int slotAfter(int offset) const;
    int activeSlot() const { return activeSlot_; }
    Vehicle* activeVehicle() { return vehicle(activeSlot_); }
    void deleteAllObjects();
    int slotCount() const { return static_cast<int>(vehicles_.size()); }
    Vehicle* vehicle(int slot);
    void setGravity(float gravity);
    void setWind(const Vector3& velocity) { wind_ = velocity; }
    void resetActiveVehicle();

    void resetGroundModels();
    void setGroundModel(const GroundModel& model, const std::string& name);
    int groundModelIndex(const std::string& name) const;
    void queueLuaCommand(const std::string& command) { commands_.push_back(command); }
    void setPersistentData(const std::string& data) { persistentData_ = data; }
    const std::string& persistentData() const { return persistentData_; }

    GameHost& host() { return host_; }
    PhysicsWorld& world() { return world_; }
    script::LuaState& systemLua() { return *systemLua_; }

private:
    Vehicle* createVehicle(int slot, const std::string& directory, const Vector3& position, const Quaternion& rotation);
    void renumberVehicles();

    GameHost& host_;
    PhysicsWorld world_;
    std::map<std::string, int> groundModelNames_;
    std::vector<std::unique_ptr<Vehicle>> vehicles_;
    std::unique_ptr<script::LuaState> systemLua_;
    script::LuaFunction graphicsStep_;
    std::vector<std::string> commands_;
    std::string persistentData_;
    Vector3 wind_;
    int activeSlot_ = 0;
    int createdVehicles_ = 0;
};

}
