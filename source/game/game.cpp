#include "game/game.h"

#include "platform/file_system.h"
#include "platform/log.h"
#include "resources/collada_library.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <utility>

namespace beamng {

namespace {

constexpr const char* kOptionsDialog = "optionsDlg";
constexpr const char* kOptionsPage = "/html/options.html";
constexpr const char* kMenuPage = "/html/mainmenu.html";
constexpr const char* kLoadingPage = "/html/loading.html";
constexpr const char* kPlayPage = "/html/play.html";
constexpr const char* kCommonMeshes = "vehicles/common/";
constexpr const char* kDefaultVehicle = "hatch";
constexpr const char* kDefaultColor = "0.2 0.3 0.6 1.2";
constexpr float kSpawnHeight = 0.2f;
constexpr float kLoadingDelay = 1.0f;
constexpr float kMouseSensitivity = 0.01f;
constexpr float kWheelZoomStep = 0.5f;
constexpr float kMetricsPeriod = 0.5f;
constexpr float kMaxFrameTime = 0.1f;
constexpr float kFirstFocusStep = 0.25f;
constexpr float kFocusStepGrowth = 1.05f;
constexpr std::size_t kMaxSkidMarks = 6000;

std::string argument(const torque::Arguments& arguments, std::size_t index)
{
    return index < arguments.size() ? arguments[index] : std::string{};
}

std::string directoryOf(const torque::SimObject& vehicle)
{
    return "vehicles/" + vehicle.get("JBeam", kDefaultVehicle) + "/";
}

std::string scriptString(const std::string& text)
{
    std::string result = "\"";
    for (const char c : text) {
        if (c == '\n')
            result += "\\n";
        else if (c == '\r')
            result += "\\r";
        else {
            if (c == '"' || c == '\\')
                result += '\\';
            result += c;
        }
    }
    return result + "\"";
}

}

Game::Game(GameWindow& window, AudioOutput& audio) : window_(window), audio_(audio), settings_(scripts_, window, audio)
{
    settings_.findProfile = [this](const std::string& name) { return soundProfile(name); };
    input_.run = [this](InputMap::Target target, const std::string& code) { runInput(target, code); };
}

Game::~Game()
{
    leaveLevel();
}

void Game::start()
{
    defineFunctions();
    defineCameraFunctions();
    defineVehicleFunctions();
    defineSpawnFunctions();
    defineEnvironmentFunctions();
    defineDeviceFunctions();
    defineCommands();
    settings_.defineAll();
    input_.registerFunctions(scripts_);
    loadScripts();
    window_.showPage(kMenuPage);
}

void Game::loadScripts()
{
    scripts_.setGlobal("$Server::MissionFileSpec", "levels/*.mis");
    scripts_.setGlobal("$Pref::Input::KeyboardTurnSpeed", "0.1");
    scripts_.setGlobal("$pref::Input::LinkMouseSensitivity", "1");
    scripts_.setGlobal("$cameraFov", "90");
    scripts_.setGlobal("$Server::ServerType", "SinglePlayer");
    for (const char* name : {"Canvas", "LocalClientConnection", "ServerConnection"})
        scripts_.createObject(name, name);
    cameraObject_ = scripts_.createObject("Camera", "");
    settings_.load();
    for (const char* file : {"core/scripts/client/audioDescriptions.cs", "core/art/datablocks/defaultparticle.cs",
                             "art/datablocks/audioProfiles.cs", "art/datablocks/managedDatablocks.cs", "art/datablocks/sounds.cs",
                             "art/shapes/particles/managedParticleData.cs", "art/shapes/particles/managedParticleEmitterData.cs",
                             "scripts/client/default.bind.cs", "scripts/client/beamng.cs", "scripts/client/beamng_cef.cs"})
        scripts_.runFile(file);
    particles_.load(scripts_);
}

void Game::defineFunctions()
{
    scripts_.define("vlua", [this](const torque::Arguments& a) {
        if (Vehicle* current = vehicle())
            current->queueLuaCommand(argument(a, 0));
        return std::string{};
    });
    scripts_.define("beamNGExecuteActiveObjectLua", [this](const torque::Arguments& a) { return scripts_.call("vlua", a); });
    scripts_.define("beamNGExecuteLua", [this](const torque::Arguments& a) {
        if (engine_)
            engine_->queueLuaCommand(argument(a, 0));
        return std::string{};
    });
    scripts_.define("beamNGExecuteJS", [this](const torque::Arguments& a) {
        const bool panel = argument(a, 1) == "1";
        window_.runJavaScript(panel ? "beamng.runInPanel(" + scriptString(argument(a, 0)) + ");" : argument(a, 0));
        return std::string{};
    });
    scripts_.define("startLevel", [this](const torque::Arguments& a) {
        requestedMission_ = argument(a, 0);
        loadingDelay_ = kLoadingDelay;
        window_.showPage(kLoadingPage);
        return std::string{};
    });
    scripts_.define("disconnect", [this](const torque::Arguments&) {
        leaveRequested_ = true;
        return std::string{};
    });
    scripts_.define("quit", [this](const torque::Arguments&) {
        window_.quit();
        return std::string{};
    });
    scripts_.define("Canvas::pushDialog", [this](const torque::Arguments& a) {
        if (std::find(a.begin(), a.end(), kOptionsDialog) != a.end())
            window_.showPage(kOptionsPage);
        return std::string{};
    });
    scripts_.define("MessageBoxYesNo", [this](const torque::Arguments& a) {
        window_.confirm(argument(a, 0), argument(a, 1), [this, command = argument(a, 2)] { scripts_.evaluate(command); });
        return std::string{};
    });
    scripts_.define("getAppVersion", [](const torque::Arguments&) { return std::string("2.1"); });
    const auto controlled = [this](const torque::Arguments&) {
        return engine_ ? idOfVehicle(engine_->activeSlot()) : std::string{};
    };
    scripts_.define("LocalClientConnection::getControlObject", controlled);
    scripts_.define("ServerConnection::getControlObject", controlled);
    scripts_.define("ServerConnection::isControlObjectRotDampedCamera", [](const torque::Arguments&) { return std::string("0"); });
}

void Game::defineCameraFunctions()
{
    scripts_.define("beamNGCameraToggle", [this](const torque::Arguments&) {
        flying_ = false;
        if (Vehicle* current = vehicle()) {
            const int next = current->camera().mode() + 1;
            setCameraMode(next >= current->camera().internalCount() ? kExternalCamera : next);
        }
        return std::string{};
    });
    scripts_.define("beamNGCameraLookback", [this, looking = false](const torque::Arguments&) mutable {
        looking = !looking;
        if (Vehicle* current = vehicle())
            current->camera().lookBack(looking);
        return std::string{};
    });
    scripts_.define("beamNGResetCamera", [this](const torque::Arguments&) {
        if (Vehicle* current = vehicle())
            current->camera().resetView();
        return std::string{};
    });
    scripts_.define("beamNGZoom", [this](const torque::Arguments& a) {
        if (Vehicle* current = vehicle())
            current->camera().zoom(static_cast<float>(torque::toNumber(argument(a, 0))));
        return std::string{};
    });
    scripts_.define("toggleCamera", [this](const torque::Arguments& a) {
        if (torque::toBool(argument(a, 0))) {
            flying_ = !flying_;
            freeCamera_.startFrom(view_);
        }
        return std::string{};
    });
}

void Game::defineVehicleFunctions()
{
    scripts_.define("beamNGResetPhysics", [this](const torque::Arguments&) {
        if (engine_)
            engine_->resetActiveVehicle();
        skidMarks_.clear();
        return std::string{};
    });
    scripts_.define("beamNGTogglePhysics", [this](const torque::Arguments&) {
        if (engine_)
            setPhysicsEnabled(!engine_->enabled());
        return std::string{};
    });
    scripts_.define("beamNGsetPhysicsEnabled", [this](const torque::Arguments& a) {
        if (engine_)
            setPhysicsEnabled(torque::toBool(argument(a, 0)));
        return std::string{};
    });
    scripts_.define("beamNGReloadCurrentVehicle", [this](const torque::Arguments&) {
        if (engine_)
            reloadRequests_.insert(engine_->activeSlot());
        return std::string{};
    });
    scripts_.define("beamNGReloadAllVehicles", [this](const torque::Arguments&) {
        for (int slot = 0; engine_ && slot < engine_->slotCount(); ++slot)
            reloadRequests_.insert(slot);
        return std::string{};
    });
    scripts_.define("BeamNGVehicle::requestReload", [this](const torque::Arguments& a) {
        reloadRequests_.insert(slotOf(argument(a, 0)));
        return std::string{};
    });
    scripts_.define("beamNGReloadSystemLua", [this](const torque::Arguments&) {
        if (engine_)
            engine_->reloadSystemLua();
        return std::string{};
    });
    scripts_.define("beamNGSwitchVehicle", [this](const torque::Arguments& a) {
        if (engine_)
            activateVehicle(engine_->slotAfter(a.empty() ? 1 : static_cast<int>(torque::toNumber(a.front()))));
        return std::string{};
    });
    scripts_.define("beamNGcommitCollisionDebug", [this](const torque::Arguments&) {
        if (level_)
            level_->buildCollision(*engine_);
        return std::string{};
    });
    scripts_.define("BeamNGVehicle::lua", [this](const torque::Arguments& a) {
        if (Vehicle* target = engine_ ? engine_->vehicle(slotOf(argument(a, 0))) : nullptr)
            target->queueLuaCommand(argument(a, 1));
        return std::string{};
    });
}

void Game::defineSpawnFunctions()
{
    scripts_.define("spawnObject", [this](const torque::Arguments& a) {
        const std::string dataBlock = argument(a, 1);
        return scripts_.evaluate("return new " + argument(a, 0) + "(" + argument(a, 2) + ") { "
                                 + (dataBlock.empty() ? std::string{} : "dataBlock = \"" + dataBlock + "\"; ") + argument(a, 3) + " };");
    });
    scripts_.define("BeamNGVehicle::spawnObject", [this](const torque::Arguments& a) {
        const torque::ObjectPointer object = scripts_.findObject(argument(a, 0));
        if (engine_ && object && slotOf(argument(a, 0)) < 0)
            spawnVehicle(object, object->vector("position", view_.position));
        return std::string{};
    });
    scripts_.define("BeamNGVehicle::delete", [this](const torque::Arguments& a) {
        removeVehicle(slotOf(argument(a, 0)));
        return std::string{};
    });
    scripts_.define("LocalClientConnection::setControlObject", [this](const torque::Arguments& a) {
        activateVehicle(slotOf(argument(a, 1)));
        return std::string{};
    });
    scripts_.define("ServerConnection::getCameraObject", [this](const torque::Arguments&) {
        if (!flying_ && vehicle())
            return idOfVehicle(engine_->activeSlot());
        cameraObject_->set("position", torque::fromVector(view_.position));
        return std::to_string(cameraObject_->id());
    });
}

void Game::defineEnvironmentFunctions()
{
    scripts_.define("beamNGGetEnvironment", [this](const torque::Arguments&) { return environment_.describe(); });
    scripts_.define("beamNGResetEnvironment", [this](const torque::Arguments&) {
        environment_ = initialEnvironment_;
        if (level_)
            environment_.apply(*level_, *engine_);
        return std::string{};
    });
    scripts_.define("beamNGSetEnvironment", [this](const torque::Arguments& a) {
        if (level_ && environment_.set(argument(a, 0), static_cast<float>(torque::toNumber(argument(a, 1)))))
            environment_.apply(*level_, *engine_);
        return std::string{};
    });
}

void Game::defineDeviceFunctions()
{
    const auto property = [this](const std::string& name, std::string (*read)(const InputDevice&)) {
        scripts_.define(name, [this, read](const torque::Arguments& a) {
            const auto device = std::find_if(devices_.begin(), devices_.end(), [&](const InputDevice& candidate) { return candidate.name == argument(a, 0); });
            return device == devices_.end() ? std::string{} : read(*device);
        });
    };
    property("getProductName", [](const InputDevice& device) { return device.productName; });
    property("getProductGUID", [](const InputDevice& device) { return device.guid(); });
    property("getVendorIDProductID", [](const InputDevice& device) { return device.vendorAndProduct(); });
    property("getFeaturesString", [](const InputDevice& device) { return device.features(); });
    scripts_.define("isJoystickDetected", [this](const torque::Arguments&) { return std::string(devices_.empty() ? "0" : "1"); });
    scripts_.define("getRegisteredDevices", [this](const torque::Arguments&) {
        std::string names;
        for (const InputDevice& device : devices_)
            names += (names.empty() ? "" : " ") + device.name;
        return names;
    });
    scripts_.define("sendJavaScriptInputHardwareInfo", [this](const torque::Arguments&) {
        window_.runJavaScript("sendInputHardwareInfo(" + describe(devices_) + ");");
        return std::string{};
    });
    scripts_.define("enableUIControlForwarding", [this](const torque::Arguments&) {
        forwardsInput_ = true;
        return std::string{};
    });
    scripts_.define("disableUIControlForwarding", [this](const torque::Arguments&) {
        forwardsInput_ = false;
        return std::string{};
    });
    scripts_.define("BeamNGVehicle::getActionMap", [this](const torque::Arguments&) {
        const torque::ObjectPointer map = scripts_.findObject("moveMap");
        return map ? std::to_string(map->id()) : std::string{};
    });
}

void Game::defineCommands()
{
    scripts_.define("commandToServer", [this](const torque::Arguments& a) {
        if (torque::sameText(argument(a, 0), "dropCameraAtPlayer")) {
            freeCamera_.startFrom(view_);
            flying_ = true;
        } else if (Vehicle* current = torque::sameText(argument(a, 0), "dropPlayerAtCamera") ? vehicle() : nullptr) {
            const float ground = level_->terrain.heightAt(view_.position.x, view_.position.y) + kSpawnHeight;
            current->place({view_.position.x, view_.position.y, std::fmax(view_.position.z, ground)}, {});
            flying_ = false;
        }
        return std::string{};
    });
    scripts_.define("metrics", [this](const torque::Arguments& a) {
        showsMetrics_ = !argument(a, 0).empty() && !(showsMetrics_ && a.size() == 1 && argument(a, 0) == shownMetrics_);
        shownMetrics_ = argument(a, 0);
        if (!showsMetrics_)
            window_.runJavaScript("showMetrics('');");
        return std::string{};
    });
    for (const char* name : {"slua", "LuaExecuteString"})
        scripts_.define(name, [this](const torque::Arguments& a) { return scripts_.call("beamNGExecuteLua", a); });
    scripts_.define("LuaReload", [this](const torque::Arguments&) { return scripts_.call("beamNGReloadSystemLua", {}); });
}

void Game::showMetrics(float frameTime)
{
    metricsTime_ += frameTime;
    ++metricsFrames_;
    if (!showsMetrics_ || metricsTime_ < kMetricsPeriod)
        return;
    char text[160];
    std::snprintf(text, sizeof text, "showMetrics('%.0f fps, %.1f ms, vehicles: %d, particles: %d');", static_cast<double>(metricsFrames_) / static_cast<double>(metricsTime_),
                  static_cast<double>(metricsTime_) * 1000.0 / metricsFrames_, engine_->slotCount(), static_cast<int>(particles_.particles().size()));
    window_.runJavaScript(text);
    metricsTime_ = 0.0f;
    metricsFrames_ = 0;
}

GraphicsSettings Game::graphicsSettings() const
{
    GraphicsSettings settings = readGraphicsSettings(scripts_);
    settings.textureVersion = settings_.textureVersion();
    return settings;
}

float Game::focusDistance(float farthest) const
{
    if (!engine_ || !level_)
        return farthest;
    const StaticCollision& objects = engine_->world().staticCollision();
    float step = kFirstFocusStep;
    for (float distance = step; distance < farthest; distance += step) {
        const Vector3 point = view_.position + view_.rotation.columnY * distance;
        if (point.z <= level_->terrain.heightAt(point.x, point.y) || objects.test(point, step * 0.5f).nearSurface)
            return distance;
        step *= kFocusStepGrowth;
    }
    return farthest;
}

void Game::runInput(InputMap::Target target, const std::string& code)
{
    if (!playing())
        return;
    switch (target) {
    case InputMap::Target::VehicleLua:
        if (Vehicle* current = vehicle())
            current->queueLuaCommand(code);
        break;
    case InputMap::Target::SystemLua:
        engine_->queueLuaCommand(code);
        break;
    default:
        scripts_.evaluate(code);
        break;
    }
}

void Game::handlePageMessage(const std::string& kind, const std::string& code)
{
    if (kind == "script")
        scripts_.evaluate(code);
    else if (kind == "vehicle" && vehicle())
        vehicle()->queueLuaCommand(code);
    else if ((kind == "system" || kind == "engine") && engine_)
        engine_->queueLuaCommand(code);
}

void Game::handleKey(const std::string& modifiers, const std::string& key, bool pressed)
{
    if (pressed && playing())
        input_.press("keyboard", modifiers, key);
    else if (!pressed)
        input_.release("keyboard", key);
}

void Game::handleDeviceButton(const std::string& device, const std::string& button, bool pressed)
{
    forwardInput(device, button, pressed ? 1.0f : 0.0f);
    if (pressed && playing())
        input_.press(device, {}, button);
    else if (!pressed)
        input_.release(device, button);
}

void Game::handleDeviceAxis(const std::string& device, const std::string& axis, float value)
{
    forwardInput(device, axis, value);
    if (playing())
        input_.moveAxis(device, axis, value);
}

void Game::forwardInput(const std::string& device, const std::string& control, float value)
{
    if (forwardsInput_)
        window_.runJavaScript("controllerUpdateValue('" + device + "', '" + control + "', " + std::to_string(value) + ");");
}

void Game::setInputDevices(std::vector<InputDevice> devices)
{
    devices_ = std::move(devices);
    if (playing())
        scripts_.evaluate("reloadInputMaps();");
}

void Game::handleMouseLook(float dx, float dy)
{
    const auto add = [&](const char* name, float amount) {
        scripts_.setGlobal(name, torque::fromNumber(torque::toNumber(scripts_.global(name)) + static_cast<double>(amount * kMouseSensitivity)));
    };
    add("$mvYaw", dx);
    add("$mvPitch", dy);
}

void Game::handleZoom(float amount)
{
    if (Vehicle* current = vehicle())
        current->camera().zoom(amount * kWheelZoomStep);
}

void Game::loadLevel(const std::string& mission)
{
    leaveLevel();
    auto level = std::make_unique<Level>();
    level->materials.loadScripts(scripts_, kCommonMeshes);
    for (const std::string& folder : files::listDirectory("vehicles")) {
        if (files::directoryExists("vehicles/" + folder) && "vehicles/" + folder + "/" != kCommonMeshes)
            level->materials.loadScripts(scripts_, "vehicles/" + folder + "/");
    }
    if (!level->load(scripts_, mission)) {
        log::error("unable to load level " + mission);
        window_.showPage(kMenuPage);
        return;
    }
    auto engine = std::make_unique<BeamEngine>(*this);
    engine_ = std::move(engine);
    if (!engine_->initialize())
        log::error("system scripts failed to start");
    level->buildCollision(*engine_);
    level_ = std::move(level);
    initialEnvironment_ = environment_ = Environment(*level_);
    ++levelNumber_;
    for (const torque::ObjectPointer& object : scripts_.objectsOfClass("BeamNGTrigger"))
        triggers_.emplace_back(*object);
    for (const AmbientSound& sound : level_->sounds) {
        SoundProfile profile = soundProfile(sound.profile);
        profile.loops = true;
        profile.positional = true;
        profile.referenceDistance = sound.referenceDistance;
        profile.maximumDistance = sound.maximumDistance;
        if (SoundSource* source = audio_.createSource(profile)) {
            source->setPosition(sound.position);
            source->setVolume(sound.volume);
            source->play(0.0f);
            ambientSounds_.push_back(source);
        }
    }
    const torque::ObjectPointer player = scripts_.createObject("BeamNGVehicle", "thePlayer");
    player->set("JBeam", kDefaultVehicle);
    player->set("color", kDefaultColor);
    spawnVehicle(player, level_->spawnPosition + Vector3{0.0f, 0.0f, kSpawnHeight});
    player->set("vehiclePath", directoryOf(*player));
    scripts_.evaluate("reloadInputMaps();");
    window_.showPage(kPlayPage);
}

void Game::leaveLevel()
{
    input_.releaseAll();
    for (const torque::ObjectPointer& object : vehicleObjects_)
        scripts_.removeObject(object);
    vehicleObjects_.clear();
    reloadRequests_.clear();
    triggers_.clear();
    for (SoundSource* source : ambientSounds_)
        audio_.deleteSource(source);
    ambientSounds_.clear();
    engine_.reset();
    level_.reset();
    meshLibraries_.clear();
    particles_.clear();
    skidMarks_.clear();
    flying_ = false;
}

int Game::slotOf(const std::string& object) const
{
    const auto found = std::find(vehicleObjects_.begin(), vehicleObjects_.end(), scripts_.findObject(object));
    return found == vehicleObjects_.end() ? -1 : static_cast<int>(found - vehicleObjects_.begin());
}

std::string Game::idOfVehicle(int slot)
{
    const Vehicle* vehicle = engine_->vehicle(slot);
    if (!vehicle)
        return {};
    const torque::ObjectPointer& object = vehicleObjects_[static_cast<std::size_t>(slot)];
    object->set("position", torque::fromVector(vehicle->body().referencePosition()));
    return std::to_string(object->id());
}

void Game::spawnVehicle(const torque::ObjectPointer& object, const Vector3& position)
{
    const Vector3 place{position.x, position.y, std::fmax(position.z, level_->terrain.heightAt(position.x, position.y) + kSpawnHeight)};
    Vehicle* spawned = engine_->spawnObject(directoryOf(*object), place, {});
    if (!spawned)
        return;
    if (!object->name().empty())
        spawned->name = object->name();
    vehicleObjects_.push_back(object);
    window_.runJavaScript("sendCompleteObjectState();");
}

void Game::reloadVehicle(int slot)
{
    Vehicle* old = engine_->vehicle(slot);
    if (!old)
        return;
    const int mode = old->camera().mode();
    const torque::ObjectPointer object = vehicleObjects_[static_cast<std::size_t>(slot)];
    const int remaining = engine_->slotCount();
    engine_->reloadVehicle(slot, directoryOf(*object));
    if (engine_->slotCount() < remaining) {
        vehicleObjects_.erase(vehicleObjects_.begin() + slot);
        scripts_.removeObject(object);
        activateVehicle(std::min(engine_->activeSlot(), engine_->slotCount() - 1));
        return;
    }
    engine_->vehicle(slot)->camera().setMode(mode);
    window_.runJavaScript("sendCompleteObjectState();");
}

void Game::removeVehicle(int slot)
{
    if (!engine_ || !engine_->vehicle(slot))
        return;
    input_.releaseAll();
    engine_->removeVehicle(slot);
    scripts_.removeObject(vehicleObjects_[static_cast<std::size_t>(slot)]);
    vehicleObjects_.erase(vehicleObjects_.begin() + slot);
    reloadRequests_.clear();
    activateVehicle(engine_->activeSlot());
}

void Game::activateVehicle(int slot)
{
    if (!engine_ || !engine_->vehicle(slot))
        return;
    input_.releaseAll();
    engine_->activateVehicle(slot);
    window_.runJavaScript("sendCompleteObjectState();");
}

void Game::setPhysicsEnabled(bool enabled)
{
    engine_->setEnabled(enabled);
    window_.runJavaScript(std::string("updatePhysicsState(") + (enabled ? "true" : "false") + ");");
}

void Game::setCameraMode(int mode)
{
    vehicle()->camera().setMode(mode);
    window_.runJavaScript("HookManager.trigger('CameraChange', {'mode':" + std::to_string(vehicle()->camera().mode()) + "});");
}

bool Game::insideVehicle() const
{
    const Vehicle* current = engine_ ? engine_->vehicle(engine_->activeSlot()) : nullptr;
    return current && !flying_ && current->cameraMode() != kExternalCamera;
}

Color4 Game::vehicleColor(int slot) const
{
    const Color4 color = toColor(vehicleObjects_[static_cast<std::size_t>(slot)]->get("color"), {});
    return color.r + color.g + color.b + color.a == 0.0f ? toColor(kDefaultColor, {}) : color;
}

void Game::update(float frameTime)
{
    frameTime = std::min(frameTime, kMaxFrameTime);
    frameTime_ = frameTime;
    time_ += static_cast<double>(frameTime);
    scripts_.runScheduled(static_cast<double>(frameTime) * 1000.0);
    if (std::exchange(leaveRequested_, false)) {
        leaveLevel();
        window_.showPage(kMenuPage);
    }
    if (!requestedMission_.empty()) {
        loadingDelay_ -= frameTime;
        if (loadingDelay_ <= 0.0f)
            loadLevel(std::exchange(requestedMission_, {}));
        return;
    }
    if (!playing())
        return;
    for (const int slot : std::exchange(reloadRequests_, {}))
        reloadVehicle(slot);
    engine_->update(frameTime);
    for (Trigger& trigger : triggers_)
        trigger.update(*engine_, frameTime);
    for (int slot = 0; slot < engine_->slotCount(); ++slot) {
        for (const ParticleBurst& burst : engine_->vehicle(slot)->takeParticles())
            particles_.emit(burst);
        for (const SkidMark& mark : engine_->vehicle(slot)->takeSkidMarks())
            skidMarks_.push_back(mark);
    }
    if (skidMarks_.size() > kMaxSkidMarks)
        skidMarks_.erase(skidMarks_.begin(), skidMarks_.end() - static_cast<std::ptrdiff_t>(kMaxSkidMarks));
    if (engine_->enabled())
        particles_.update(frameTime * engine_->simulationTimeScale());
    updateCamera(frameTime);
    showMetrics(frameTime);
    audio_.update({view_.position, view_.rotation.columnX});
}

void Game::updateCamera(float frameTime)
{
    const auto value = [this](const char* name) { return static_cast<float>(torque::toNumber(scripts_.global(name))); };
    CameraInput look;
    look.yaw = value("$mvYaw");
    look.pitch = value("$mvPitch");
    look.yawRate = value("$mvYawLeftSpeed") - value("$mvYawRightSpeed");
    look.pitchRate = value("$mvPitchDownSpeed") - value("$mvPitchUpSpeed");
    look.zoomRate = value("$mvZoomInSpeed") - value("$mvZoomOutSpeed");
    scripts_.setGlobal("$mvYaw", "0");
    scripts_.setGlobal("$mvPitch", "0");
    if (flying_) {
        freeCamera_.update(look, {value("$mvRightAction") - value("$mvLeftAction"), value("$mvForwardAction") - value("$mvBackwardAction"),
                                  value("$mvUpAction") - value("$mvDownAction")}, frameTime);
        view_ = freeCamera_.view();
    } else if (Vehicle* current = vehicle()) {
        current->camera().update(look, frameTime);
        view_ = current->camera().view();
        view_.position += current->drawnShift();
        if (current->camera().mode() == kExternalCamera)
            view_.position.z = std::fmax(view_.position.z, level_->terrain.heightAt(view_.position.x, view_.position.y) + 0.2f);
    }
}

void Game::executeJavaScript(const std::string& code, int)
{
    window_.runJavaScript(code);
}

SoundProfile Game::soundProfile(const std::string& name) const
{
    SoundProfile profile;
    const torque::ObjectPointer object = scripts_.findObject(name);
    if (!object)
        return profile;
    profile.file = object->get("fileName");
    if (!files::fileExists(profile.file)) {
        for (const char* extension : {".ogg", ".wav"}) {
            if (files::fileExists(profile.file + extension))
                profile.file += extension;
        }
    }
    profile.group = settings_.channelOf(object->get("description"));
    if (const torque::ObjectPointer description = scripts_.findObject(object->get("description"))) {
        profile.loops = description->flag("isLooping", false);
        profile.positional = description->flag("is3D", false);
        profile.volume = description->number("volume", 1.0f);
        profile.referenceDistance = description->number("referenceDistance", 1.0f);
        profile.maximumDistance = description->number("maxDistance", 100.0f);
    }
    return profile;
}

void Game::playSoundOnce(const std::string& profile, const Vector3& position, float volume, float pitch)
{
    audio_.playOnce(soundProfile(profile), position, volume, pitch);
}

SoundSource* Game::createSoundSource(const std::string& profile)
{
    return audio_.createSource(soundProfile(profile));
}

void Game::deleteSoundSource(SoundSource* source)
{
    audio_.deleteSource(source);
}

std::shared_ptr<MeshLibrary> Game::vehicleMeshes(const std::string& directory)
{
    std::shared_ptr<MeshLibrary>& library = meshLibraries_[directory];
    if (!library) {
        const auto loaded = std::make_shared<ColladaLibrary>();
        loaded->loadDirectory(directory);
        loaded->loadDirectory(kCommonMeshes);
        library = loaded;
    }
    return library;
}

}
