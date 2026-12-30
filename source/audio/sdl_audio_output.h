#pragma once

#include "audio/sound_data.h"
#include "audio/sound_placement.h"

#include <SDL3/SDL_audio.h>

#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

namespace beamng {

class SdlAudioOutput final : public AudioOutput {
public:
    SdlAudioOutput();
    ~SdlAudioOutput() override;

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
    struct Voice {
        std::shared_ptr<const SoundData> sound;
        bool loops = false;
        bool playing = false;
        double position = 0.0;
        float rate = 1.0f;
        float left = 0.0f;
        float right = 0.0f;
        float wantedLeft = 0.0f;
        float wantedRight = 0.0f;
    };
    class Source;

    static void SDLCALL fill(void* self, SDL_AudioStream* stream, int additional, int total);
    void mix(std::vector<float>& output);
    static void mixVoice(Voice& voice, std::vector<float>& output);
    bool open(SDL_AudioDeviceID device);
    std::shared_ptr<const SoundData> soundNamed(const std::string& file);
    SoundPlacement place(const SoundProfile& profile, const Vector3& position, float volume) const;
    static void setGains(Voice& voice, const SoundPlacement& placement);

    std::mutex mutex_;
    SDL_AudioStream* stream_ = nullptr;
    std::vector<std::unique_ptr<Source>> sources_;
    std::vector<Voice> effects_;
    std::map<std::string, std::shared_ptr<const SoundData>> sounds_;
    std::map<std::string, float> groupVolumes_;
    Listener listener_;
    float masterVolume_ = 0.8f;
    bool paused_ = false;
};

}
