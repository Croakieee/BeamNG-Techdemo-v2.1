#pragma once

#include "game/audio_output.h"
#include "game/game_window.h"
#include "torque/interpreter.h"

#include <functional>
#include <map>
#include <string>

namespace beamng {

class SettingsFunctions {
public:
    SettingsFunctions(torque::Interpreter& scripts, GameWindow& window, AudioOutput& audio) : scripts_(scripts), window_(window), audio_(audio) {}

    void defineAll();
    void load();
    void save();
    std::string channelOf(const std::string& description) const;
    int textureVersion() const { return textureVersion_; }

    std::function<SoundProfile(const std::string&)> findProfile;

private:
    void defineVideo();
    void defineEffects();
    void defineAudio();
    void applyVideoMode(const torque::Arguments& arguments);
    std::string setEffectEnabled(const std::string& name, bool enabled);
    void updateVolume(const std::string& channel);
    bool selectDevice(const std::string& name);
    std::string modeText(const VideoMode& mode) const;

    torque::Interpreter& scripts_;
    GameWindow& window_;
    AudioOutput& audio_;
    std::map<std::string, float> volumes_;
    std::string device_;
    int textureVersion_ = 0;
};

}
