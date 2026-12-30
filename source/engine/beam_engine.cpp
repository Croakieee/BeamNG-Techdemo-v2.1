#include "engine/beam_engine.h"

#include "platform/log.h"
#include "scripting/bindings.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <utility>

namespace beamng {

namespace {

constexpr const char* kSystemScript = "lua/system/main.lua";

std::string lowerCase(std::string text)
{
    std::transform(text.begin(), text.end(), text.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return text;
}

}

BeamEngine::BeamEngine(GameHost& host)
    : host_(host), world_(SimulationSettings{})
{
}

BeamEngine::~BeamEngine()
{
    deleteAllObjects();
}

bool BeamEngine::initialize()
{
    systemLua_ = std::make_unique<script::LuaState>("S0");
    script::registerSystem(*systemLua_, *this);
    if (!systemLua_->runFile(kSystemScript))
        return false;
    graphicsStep_.bind(*systemLua_, "graphicsStep");
    return true;
}

void BeamEngine::reloadSystemLua()
{
    graphicsStep_ = {};
    initialize();
}

void BeamEngine::update(float frameTime)
{
    if (systemLua_) {
        const std::vector<std::string> commands = std::exchange(commands_, {});
        for (const std::string& command : commands)
            systemLua_->runString(command);
        graphicsStep_(frameTime);
    }
    for (const auto& vehicle : vehicles_)
        vehicle->body().setWind(wind_);
    world_.update(frameTime);
    for (const auto& vehicle : vehicles_) {
        vehicle->updateVisuals();
        if (vehicle->body().loaded())
            vehicle->setUnsimulatedTime(world_.unsimulatedTime());
    }
}

void BeamEngine::setSimulationTimeScale(float scale)
{
    world_.setTimeScale(scale);
    char command[96];
    std::snprintf(command, sizeof command, "engineEvent('timescale', %f)", static_cast<double>(scale));
    queueLuaCommand(command);
}

Vehicle* BeamEngine::createVehicle(int slot, const std::string& directory, const Vector3& position, const Quaternion& rotation)
{
    auto body = std::make_unique<BeamObject>(world_.settings());
    BeamObject& object = *body;
    world_.insertObject(slot, std::move(body));
    auto created = std::make_unique<Vehicle>(*this, object, slot, ++createdVehicles_, directory);
    Vehicle& vehicle = *created;
    vehicles_.insert(vehicles_.begin() + slot, std::move(created));
    if (!vehicle.load()) {
        log::error("unable to load vehicle " + directory);
        vehicles_.erase(vehicles_.begin() + slot);
        world_.removeObject(slot);
        return nullptr;
    }
    vehicle.place(position, rotation);
    renumberVehicles();
    queueLuaCommand("engineEvent('spawn')");
    return &vehicle;
}

Vehicle* BeamEngine::spawnObject(const std::string& directory, const Vector3& position, const Quaternion& rotation)
{
    if (slotCount() >= kMaxVehicles) {
        log::error("no free vehicle slot for " + directory);
        return nullptr;
    }
    return createVehicle(slotCount(), directory, position, rotation);
}

void BeamEngine::reloadVehicle(int slot, const std::string& directory)
{
    Vehicle* old = vehicle(slot);
    if (!old)
        return;
    old->runCommands();
    old->lua().runString("exportPersistentData()");
    const std::string data = old->directory() == directory ? old->persistentData() : std::string{};
    const Vector3 position = old->body().referencePosition();
    const std::string name = old->name;
    vehicles_.erase(vehicles_.begin() + slot);
    world_.removeObject(slot);
    Vehicle* fresh = createVehicle(slot, directory, position, {});
    renumberVehicles();
    if (!fresh)
        return;
    fresh->name = name;
    if (!data.empty())
        fresh->queueLuaCommand("importPersistentData([==[" + data + "]==])");
}

void BeamEngine::removeVehicle(int slot)
{
    if (!vehicle(slot))
        return;
    vehicles_.erase(vehicles_.begin() + slot);
    world_.removeObject(slot);
    if (activeSlot_ > slot || activeSlot_ >= slotCount())
        activeSlot_ = std::max(activeSlot_ - 1, 0);
    renumberVehicles();
    queueLuaCommand("engineEvent('despawn')");
}

void BeamEngine::activateVehicle(int slot)
{
    if (vehicle(slot))
        activeSlot_ = slot;
    renumberVehicles();
}

int BeamEngine::slotAfter(int offset) const
{
    const int slot = activeSlot_ + offset;
    if (slot < 0)
        return slotCount() - 1;
    return slot >= slotCount() ? 0 : slot;
}

void BeamEngine::renumberVehicles()
{
    for (int slot = 0; slot < slotCount(); ++slot) {
        Vehicle& current = *vehicles_[static_cast<std::size_t>(slot)];
        current.setSlot(slot);
        current.setActivationMode(slot == activeSlot_ ? 1 : 0);
    }
}

void BeamEngine::deleteAllObjects()
{
    vehicles_.clear();
    activeSlot_ = 0;
    while (world_.objectCount() > 0)
        world_.removeObject(world_.objectCount() - 1);
}

Vehicle* BeamEngine::vehicle(int slot)
{
    return slot >= 0 && slot < slotCount() ? vehicles_[static_cast<std::size_t>(slot)].get() : nullptr;
}

void BeamEngine::setGravity(float gravity)
{
    world_.setGravity(gravity);
    for (const auto& vehicle : vehicles_)
        vehicle->body().setGravity(gravity);
}

void BeamEngine::resetActiveVehicle()
{
    if (Vehicle* current = activeVehicle())
        current->requestReset(kResetPhysics);
    queueLuaCommand("engineEvent('reset')");
}

void BeamEngine::resetGroundModels()
{
    groundModelNames_.clear();
    world_.clearGroundModels();
}

void BeamEngine::setGroundModel(const GroundModel& model, const std::string& name)
{
    groundModelNames_[lowerCase(name)] = world_.addGroundModel(model);
}

int BeamEngine::groundModelIndex(const std::string& name) const
{
    const auto found = groundModelNames_.find(lowerCase(name));
    if (found == groundModelNames_.end()) {
        log::error("unknown ground model: " + name);
        return 0;
    }
    return found->second;
}

}
