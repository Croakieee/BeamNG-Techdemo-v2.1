#pragma once

#include "audio/sound_placement.h"

#import <AVFoundation/AVFoundation.h>

#include <map>
#include <memory>
#include <vector>

@class SoundMixer;

namespace beamng {

class MacAudioOutput final : public AudioOutput {
public:
    MacAudioOutput();
    ~MacAudioOutput() override;

    SoundSource* createSource(const SoundProfile& profile) override;
    void deleteSource(SoundSource* source) override;
    void playOnce(const SoundProfile& profile, const Vector3& position, float volume, float pitch) override;
    void update(const Listener& listener) override;
    void setMasterVolume(float volume) override;
    void setGroupVolume(const std::string& group, float volume) override;
    void setPaused(bool paused) override;
    std::vector<std::string> devices() const override;
    bool selectDevice(const std::string& name) override;

private:
    class Source;

    SoundPlacement place(const SoundProfile& profile, const Vector3& position, float volume) const;
    void sendSources();

    dispatch_queue_t queue_;
    dispatch_semaphore_t idle_;
    SoundMixer* mixer_;
    std::vector<std::unique_ptr<Source>> sources_;
    std::map<std::string, float> groupVolumes_;
    Listener listener_;
    bool paused_ = false;
};

}
