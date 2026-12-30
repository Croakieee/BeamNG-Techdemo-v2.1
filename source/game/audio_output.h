#pragma once

#include "engine/game_host.h"

#include <string>
#include <vector>

namespace beamng {

struct SoundProfile {
    std::string file;
    std::string group;
    bool loops = false;
    bool positional = false;
    float volume = 1.0f;
    float referenceDistance = 1.0f;
    float maximumDistance = 100.0f;
};

struct Listener {
    Vector3 position;
    Vector3 right{1.0f, 0.0f, 0.0f};
};

class AudioOutput {
public:
    virtual ~AudioOutput() = default;
    virtual SoundSource* createSource(const SoundProfile& profile) = 0;
    virtual void deleteSource(SoundSource* source) = 0;
    virtual void playOnce(const SoundProfile& profile, const Vector3& position, float volume, float pitch) = 0;
    virtual void update(const Listener& listener) = 0;
    virtual void setMasterVolume(float volume) = 0;
    virtual void setGroupVolume(const std::string& group, float volume) = 0;
    virtual void setPaused(bool paused) = 0;
    virtual std::vector<std::string> devices() const = 0;
    virtual bool selectDevice(const std::string& name) = 0;
};

}
