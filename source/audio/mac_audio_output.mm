#include "audio/mac_audio_output.h"

#include "audio/output_devices.h"
#include "platform/file_system.h"

#import "audio/sound_mixer.h"

#include <algorithm>
#include <cmath>

namespace beamng {

namespace {

struct ChannelUpdate {
    SoundChannel* channel = nil;
    SoundChannelState state = SoundChannelStopped;
    float gain = 0.0f;
    float pan = 0.0f;
    float rate = 1.0f;
};

NSString* filePath(const std::string& file)
{
    return file.empty() ? @"" : [NSString stringWithUTF8String:files::readablePath(file).c_str()];
}

}

class MacAudioOutput::Source final : public SoundSource {
public:
    SoundProfile profile;
    SoundChannel* channel = nil;
};

MacAudioOutput::MacAudioOutput()
    : queue_(dispatch_queue_create("com.beamng.techdemo.sound", DISPATCH_QUEUE_SERIAL)), idle_(dispatch_semaphore_create(1)), mixer_([SoundMixer new])
{
    SoundMixer* mixer = mixer_;
    dispatch_async(queue_, ^{ [mixer start]; });
}

MacAudioOutput::~MacAudioOutput()
{
    SoundMixer* mixer = mixer_;
    dispatch_sync(queue_, ^{ [mixer stop]; });
}

SoundPlacement MacAudioOutput::place(const SoundProfile& profile, const Vector3& position, float volume) const
{
    SoundPlacement placement = placeSound(profile, position, volume, listener_);
    const auto group = groupVolumes_.find(profile.group);
    placement.gain *= group == groupVolumes_.end() ? 1.0f : group->second;
    return placement;
}

SoundSource* MacAudioOutput::createSource(const SoundProfile& profile)
{
    auto source = std::make_unique<Source>();
    source->profile = profile;
    source->channel = [SoundChannel new];
    source->channel.file = filePath(profile.file);
    source->channel.loops = profile.loops;
    SoundMixer* mixer = mixer_;
    SoundChannel* channel = source->channel;
    dispatch_async(queue_, ^{ [mixer attachChannel:channel]; });
    sources_.push_back(std::move(source));
    return sources_.back().get();
}

void MacAudioOutput::deleteSource(SoundSource* source)
{
    const auto found = std::find_if(sources_.begin(), sources_.end(), [&](const auto& owned) { return owned.get() == source; });
    if (found == sources_.end())
        return;
    SoundMixer* mixer = mixer_;
    SoundChannel* channel = (*found)->channel;
    dispatch_async(queue_, ^{ [mixer detachChannel:channel]; });
    sources_.erase(found);
}

void MacAudioOutput::playOnce(const SoundProfile& profile, const Vector3& position, float volume, float pitch)
{
    if (paused_ || profile.file.empty())
        return;
    const SoundPlacement placement = place(profile, position, volume);
    SoundMixer* mixer = mixer_;
    NSString* file = filePath(profile.file);
    dispatch_async(queue_, ^{ [mixer playFile:file gain:placement.gain pan:placement.pan rate:playbackRate(pitch)]; });
}

void MacAudioOutput::sendSources()
{
    if (dispatch_semaphore_wait(idle_, DISPATCH_TIME_NOW) != 0)
        return;
    std::vector<ChannelUpdate> updates;
    for (const auto& source : sources_) {
        const SoundPlacement placement = place(source->profile, source->position(), source->volume());
        const bool audible = !paused_ && source->isPlaying() && source->volume() > 0.0f;
        const SoundChannelState state = audible ? SoundChannelPlaying : source->isStopped() ? SoundChannelStopped : SoundChannelPaused;
        updates.push_back({source->channel, state, placement.gain, placement.pan, playbackRate(source->pitch())});
    }
    SoundMixer* mixer = mixer_;
    dispatch_semaphore_t idle = idle_;
    dispatch_async(queue_, ^{
        [mixer start];
        for (const ChannelUpdate& update : updates)
            [mixer applyState:update.state gain:update.gain pan:update.pan rate:update.rate toChannel:update.channel];
        dispatch_semaphore_signal(idle);
    });
}

void MacAudioOutput::update(const Listener& listener)
{
    listener_ = listener;
    sendSources();
}

void MacAudioOutput::setMasterVolume(float volume)
{
    SoundMixer* mixer = mixer_;
    const float level = std::clamp(volume, 0.0f, 1.0f);
    dispatch_async(queue_, ^{ [mixer setMasterVolume:level]; });
}

void MacAudioOutput::setGroupVolume(const std::string& group, float volume)
{
    groupVolumes_[group] = std::clamp(volume, 0.0f, 1.0f);
}

void MacAudioOutput::setPaused(bool paused)
{
    paused_ = paused;
    sendSources();
}

std::vector<std::string> MacAudioOutput::devices() const
{
    const AudioDeviceID preferred = defaultOutputDevice();
    std::vector<std::string> names;
    for (const OutputDevice& device : listOutputDevices())
        names.insert(device.id == preferred ? names.begin() : names.end(), device.name);
    return names;
}

bool MacAudioOutput::selectDevice(const std::string& name)
{
    for (const OutputDevice& device : listOutputDevices()) {
        if (device.name != name)
            continue;
        SoundMixer* mixer = mixer_;
        const AudioDeviceID id = device.id;
        dispatch_async(queue_, ^{ [mixer selectDevice:id]; });
        return true;
    }
    return false;
}

}
