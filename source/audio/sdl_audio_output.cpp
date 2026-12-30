#include "audio/sdl_audio_output.h"

#include "audio/sound_file.h"
#include "platform/log.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace beamng {

namespace {

constexpr int kSampleRate = 48000;
constexpr int kChannels = 2;
constexpr std::size_t kMaxEffects = 12;

}

class SdlAudioOutput::Source final : public SoundSource {
public:
    SoundProfile profile;
    Voice voice;
};

SdlAudioOutput::SdlAudioOutput()
{
    open(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK);
}

SdlAudioOutput::~SdlAudioOutput()
{
    SDL_DestroyAudioStream(stream_);
}

bool SdlAudioOutput::open(SDL_AudioDeviceID device)
{
    const SDL_AudioSpec format{SDL_AUDIO_F32, kChannels, kSampleRate};
    SDL_AudioStream* stream = SDL_OpenAudioDeviceStream(device, &format, fill, this);
    if (!stream) {
        log::warning(std::string("sound is unavailable: ") + SDL_GetError());
        return false;
    }
    SDL_DestroyAudioStream(std::exchange(stream_, stream));
    SDL_ResumeAudioStreamDevice(stream_);
    return true;
}

void SDLCALL SdlAudioOutput::fill(void* self, SDL_AudioStream* stream, int additional, int)
{
    if (additional <= 0)
        return;
    std::vector<float> output(static_cast<std::size_t>(additional) / sizeof(float), 0.0f);
    static_cast<SdlAudioOutput*>(self)->mix(output);
    SDL_PutAudioStreamData(stream, output.data(), static_cast<int>(output.size() * sizeof(float)));
}

void SdlAudioOutput::mix(std::vector<float>& output)
{
    const std::lock_guard lock(mutex_);
    if (paused_)
        return;
    for (const auto& source : sources_)
        mixVoice(source->voice, output);
    for (Voice& effect : effects_)
        mixVoice(effect, output);
    for (float& sample : output)
        sample = std::clamp(sample * masterVolume_, -1.0f, 1.0f);
}

void SdlAudioOutput::mixVoice(Voice& voice, std::vector<float>& output)
{
    if (!voice.playing || !voice.sound)
        return;
    const SoundData& sound = *voice.sound;
    const auto channels = static_cast<std::size_t>(sound.channels);
    const std::size_t frames = sound.frames();
    const std::size_t count = output.size() / kChannels;
    const double step = static_cast<double>(voice.rate) * sound.sampleRate / kSampleRate;
    const float leftStep = (voice.wantedLeft - voice.left) / static_cast<float>(count);
    const float rightStep = (voice.wantedRight - voice.right) / static_cast<float>(count);
    for (std::size_t i = 0; i < count; ++i) {
        const auto frame = static_cast<std::size_t>(voice.position);
        const std::size_t next = frame + 1 < frames ? frame + 1 : voice.loops ? 0 : frame;
        const auto ratio = static_cast<float>(voice.position - static_cast<double>(frame));
        const auto sampleOf = [&](std::size_t channel) {
            return sound.samples[frame * channels + channel] * (1.0f - ratio) + sound.samples[next * channels + channel] * ratio;
        };
        voice.left += leftStep;
        voice.right += rightStep;
        output[i * 2] += sampleOf(0) * voice.left;
        output[i * 2 + 1] += sampleOf(channels > 1 ? 1 : 0) * voice.right;
        voice.position += step;
        if (voice.position < static_cast<double>(frames))
            continue;
        voice.position = std::fmod(voice.position, static_cast<double>(frames));
        if (voice.loops)
            continue;
        voice.playing = false;
        return;
    }
}

std::shared_ptr<const SoundData> SdlAudioOutput::soundNamed(const std::string& file)
{
    if (file.empty())
        return nullptr;
    const auto [entry, inserted] = sounds_.try_emplace(file);
    if (inserted)
        entry->second = loadSound(file);
    return entry->second;
}

SoundPlacement SdlAudioOutput::place(const SoundProfile& profile, const Vector3& position, float volume) const
{
    SoundPlacement placement = placeSound(profile, position, volume, listener_);
    const auto group = groupVolumes_.find(profile.group);
    placement.gain *= group == groupVolumes_.end() ? 1.0f : group->second;
    return placement;
}

void SdlAudioOutput::setGains(Voice& voice, const SoundPlacement& placement)
{
    voice.wantedLeft = placement.gain * std::fmin(1.0f - placement.pan, 1.0f);
    voice.wantedRight = placement.gain * std::fmin(1.0f + placement.pan, 1.0f);
}

SoundSource* SdlAudioOutput::createSource(const SoundProfile& profile)
{
    auto source = std::make_unique<Source>();
    source->profile = profile;
    source->voice.sound = soundNamed(profile.file);
    source->voice.loops = profile.loops;
    const std::lock_guard lock(mutex_);
    sources_.push_back(std::move(source));
    return sources_.back().get();
}

void SdlAudioOutput::deleteSource(SoundSource* source)
{
    const std::lock_guard lock(mutex_);
    sources_.erase(std::remove_if(sources_.begin(), sources_.end(), [&](const auto& owned) { return owned.get() == source; }), sources_.end());
}

void SdlAudioOutput::playOnce(const SoundProfile& profile, const Vector3& position, float volume, float pitch)
{
    Voice voice;
    voice.sound = soundNamed(profile.file);
    if (!voice.sound || paused_)
        return;
    voice.playing = true;
    voice.rate = playbackRate(pitch);
    setGains(voice, place(profile, position, volume));
    voice.left = voice.wantedLeft;
    voice.right = voice.wantedRight;
    const std::lock_guard lock(mutex_);
    const auto unused = std::find_if(effects_.begin(), effects_.end(), [](const Voice& effect) { return !effect.playing; });
    if (unused != effects_.end())
        *unused = voice;
    else if (effects_.size() < kMaxEffects)
        effects_.push_back(voice);
}

void SdlAudioOutput::update(const Listener& listener)
{
    listener_ = listener;
    const std::lock_guard lock(mutex_);
    for (const auto& source : sources_) {
        Voice& voice = source->voice;
        setGains(voice, place(source->profile, source->position(), source->volume()));
        voice.rate = playbackRate(source->pitch());
        voice.playing = source->isPlaying() && source->volume() > 0.0f;
        if (source->isStopped())
            voice.position = 0.0;
    }
}

void SdlAudioOutput::setMasterVolume(float volume)
{
    const std::lock_guard lock(mutex_);
    masterVolume_ = std::clamp(volume, 0.0f, 1.0f);
}

void SdlAudioOutput::setGroupVolume(const std::string& group, float volume)
{
    groupVolumes_[group] = std::clamp(volume, 0.0f, 1.0f);
}

void SdlAudioOutput::setPaused(bool paused)
{
    const std::lock_guard lock(mutex_);
    paused_ = paused;
}

std::vector<std::string> SdlAudioOutput::devices() const
{
    std::vector<std::string> names;
    int count = 0;
    SDL_AudioDeviceID* devices = SDL_GetAudioPlaybackDevices(&count);
    for (int i = 0; i < count; ++i) {
        if (const char* name = SDL_GetAudioDeviceName(devices[i]))
            names.push_back(name);
    }
    SDL_free(devices);
    return names;
}

bool SdlAudioOutput::selectDevice(const std::string& name)
{
    int count = 0;
    SDL_AudioDeviceID* devices = SDL_GetAudioPlaybackDevices(&count);
    bool selected = false;
    for (int i = 0; i < count && !selected; ++i) {
        const char* candidate = SDL_GetAudioDeviceName(devices[i]);
        selected = candidate && name == candidate && open(devices[i]);
    }
    SDL_free(devices);
    return selected;
}

}
