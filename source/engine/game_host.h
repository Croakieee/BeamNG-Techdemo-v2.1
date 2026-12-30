#pragma once

#include "vehicle/mesh_data.h"

#include <memory>
#include <string>

namespace beamng {

class SoundSource {
public:
    enum class State { Stopped, Playing, Paused };

    virtual ~SoundSource() = default;

    void play(float) { state_ = State::Playing; }
    void stop(float) { state_ = State::Stopped; }
    void pause(float) { state_ = State::Paused; }
    bool isPlaying() const { return state_ == State::Playing; }
    bool isStopped() const { return state_ == State::Stopped; }
    bool isPaused() const { return state_ == State::Paused; }
    bool isValid() const { return true; }

    void setVolume(float volume) { volume_ = volume; }
    void setPitch(float pitch) { pitch_ = pitch; }
    void setPosition(Vector3 position) { position_ = position; }
    void setVelocity(Vector3 velocity) { velocity_ = velocity; }
    float volume() const { return volume_; }
    float pitch() const { return pitch_; }
    Vector3 position() const { return position_; }
    Vector3 velocity() const { return velocity_; }

private:
    State state_ = State::Stopped;
    float volume_ = 1.0f;
    float pitch_ = 1.0f;
    Vector3 position_;
    Vector3 velocity_;
};

class GameHost {
public:
    virtual ~GameHost() = default;
    virtual void executeJavaScript(const std::string& code, int level) = 0;
    virtual void playSoundOnce(const std::string& profile, const Vector3& position, float volume, float pitch) = 0;
    virtual SoundSource* createSoundSource(const std::string& profile) = 0;
    virtual void deleteSoundSource(SoundSource* source) = 0;
    virtual std::shared_ptr<MeshLibrary> vehicleMeshes(const std::string& directory) = 0;
};

class SilentHost : public GameHost {
public:
    void executeJavaScript(const std::string&, int) override {}
    void playSoundOnce(const std::string&, const Vector3&, float, float) override {}
    SoundSource* createSoundSource(const std::string&) override { return nullptr; }
    void deleteSoundSource(SoundSource*) override {}
    std::shared_ptr<MeshLibrary> vehicleMeshes(const std::string&) override { return nullptr; }
};

}
