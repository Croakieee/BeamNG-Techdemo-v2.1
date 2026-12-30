#pragma once

#include "engine/beam_engine.h"
#include "game/audio_output.h"
#include "game/environment.h"
#include "game/free_camera.h"
#include "game/game_window.h"
#include "game/graphics_settings.h"
#include "game/input_device.h"
#include "game/input_map.h"
#include "game/particle_system.h"
#include "game/settings_functions.h"
#include "game/trigger.h"
#include "torque/interpreter.h"
#include "world/level.h"

#include <map>
#include <memory>
#include <set>
#include <string>
#include <vector>

namespace beamng {

class Game final : public GameHost {
public:
    Game(GameWindow& window, AudioOutput& audio);
    ~Game() override;

    void start();
    void update(float frameTime);

    void handlePageMessage(const std::string& kind, const std::string& code);
    void handleKey(const std::string& modifiers, const std::string& key, bool pressed);
    void handleDeviceButton(const std::string& device, const std::string& button, bool pressed);
    void handleDeviceAxis(const std::string& device, const std::string& axis, float value);
    void setInputDevices(std::vector<InputDevice> devices);
    void handleMouseLook(float dx, float dy);
    void handleZoom(float amount);
    void releaseKeys() { input_.releaseAll(); }

    bool playing() const { return level_ != nullptr; }
    int levelNumber() const { return levelNumber_; }
    const Level* level() const { return level_.get(); }
    Vehicle* vehicle() { return engine_ ? engine_->activeVehicle() : nullptr; }
    Color4 vehicleColor(int slot) const;
    BeamEngine* engine() { return engine_.get(); }
    const CameraView& camera() const { return view_; }
    bool insideVehicle() const;
    const ParticleSystem& particles() const { return particles_; }
    const std::vector<SkidMark>& skidMarks() const { return skidMarks_; }
    double time() const { return time_; }
    float frameTime() const { return frameTime_; }
    GraphicsSettings graphicsSettings() const;
    float focusDistance(float farthest) const;
    void saveSettings() { settings_.save(); }

    void executeJavaScript(const std::string& code, int context) override;
    void playSoundOnce(const std::string& profile, const Vector3& position, float volume, float pitch) override;
    SoundSource* createSoundSource(const std::string& profile) override;
    void deleteSoundSource(SoundSource* source) override;
    std::shared_ptr<MeshLibrary> vehicleMeshes(const std::string& directory) override;

private:
    void defineFunctions();
    void defineCameraFunctions();
    void defineVehicleFunctions();
    void loadScripts();
    void loadLevel(const std::string& mission);
    void leaveLevel();
    void defineSpawnFunctions();
    void defineEnvironmentFunctions();
    void defineDeviceFunctions();
    void defineCommands();
    void forwardInput(const std::string& device, const std::string& control, float value);
    void showMetrics(float frameTime);
    int slotOf(const std::string& object) const;
    std::string idOfVehicle(int slot);
    void spawnVehicle(const torque::ObjectPointer& object, const Vector3& position);
    void reloadVehicle(int slot);
    void removeVehicle(int slot);
    void activateVehicle(int slot);
    void setPhysicsEnabled(bool enabled);
    void setCameraMode(int mode);
    void updateCamera(float frameTime);
    void runInput(InputMap::Target target, const std::string& code);
    SoundProfile soundProfile(const std::string& name) const;

    GameWindow& window_;
    AudioOutput& audio_;
    torque::Interpreter scripts_;
    SettingsFunctions settings_;
    InputMap input_;
    std::vector<InputDevice> devices_;
    bool forwardsInput_ = false;
    bool showsMetrics_ = false;
    std::string shownMetrics_;
    float metricsTime_ = 0.0f;
    int metricsFrames_ = 0;
    std::unique_ptr<Level> level_;
    std::unique_ptr<BeamEngine> engine_;
    Environment environment_;
    Environment initialEnvironment_;
    std::map<std::string, std::shared_ptr<MeshLibrary>> meshLibraries_;
    std::vector<Trigger> triggers_;
    std::vector<SoundSource*> ambientSounds_;
    ParticleSystem particles_;
    std::vector<SkidMark> skidMarks_;
    std::vector<torque::ObjectPointer> vehicleObjects_;
    torque::ObjectPointer cameraObject_;
    FreeCamera freeCamera_;
    CameraView view_;
    bool flying_ = false;
    std::set<int> reloadRequests_;
    bool leaveRequested_ = false;
    std::string requestedMission_;
    float loadingDelay_ = 0.0f;
    int levelNumber_ = 0;
    double time_ = 0.0;
    float frameTime_ = 0.0f;
};

}
