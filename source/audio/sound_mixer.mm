#import "audio/sound_mixer.h"

#include "platform/log.h"

#include <cmath>
#include <string>

namespace {

constexpr NSUInteger kMaxEffects = 12;
constexpr float kGainStep = 0.004f;
constexpr float kRateStep = 0.002f;
constexpr float kDefaultMasterVolume = 0.8f;

}

@interface SoundChannel ()
@property(nonatomic) AVAudioPlayerNode* player;
@property(nonatomic) AVAudioUnitVarispeed* speed;
@property(nonatomic) AVAudioPCMBuffer* buffer;
@property(atomic) SoundChannelState state;
@property(nonatomic) float gain;
@property(nonatomic) float pan;
@property(nonatomic) float rate;
@end

@implementation SoundChannel
@end

@implementation SoundMixer {
    AVAudioEngine* _engine;
    NSMutableDictionary<NSString*, id>* _buffers;
    NSMutableArray<SoundChannel*>* _channels;
    NSMutableArray<SoundChannel*>* _effects;
}

- (instancetype)init
{
    self = [super init];
    _engine = [AVAudioEngine new];
    _buffers = [NSMutableDictionary new];
    _channels = [NSMutableArray new];
    _effects = [NSMutableArray new];
    _engine.mainMixerNode.outputVolume = kDefaultMasterVolume;
    return self;
}

- (void)start
{
    if (_engine.running)
        return;
    NSError* error = nil;
    if (![_engine startAndReturnError:&error]) {
        beamng::log::warning(std::string("sound is unavailable: ") + error.localizedDescription.UTF8String);
        return;
    }
    for (SoundChannel* channel in _channels) {
        [channel.player stop];
        channel.state = SoundChannelStopped;
    }
}

- (void)stop
{
    [_engine stop];
}

- (AVAudioPCMBuffer*)bufferForFile:(NSString*)file
{
    if (file.length == 0)
        return nil;
    if (id known = _buffers[file])
        return known == NSNull.null ? nil : known;
    NSError* error = nil;
    AVAudioFile* audio = [[AVAudioFile alloc] initForReading:[NSURL fileURLWithPath:file] error:&error];
    AVAudioPCMBuffer* buffer = nil;
    if (audio.length > 0) {
        buffer = [[AVAudioPCMBuffer alloc] initWithPCMFormat:audio.processingFormat frameCapacity:static_cast<AVAudioFrameCount>(audio.length)];
        if (![audio readIntoBuffer:buffer error:&error])
            buffer = nil;
    }
    if (!buffer)
        beamng::log::warning(std::string("unable to read sound ") + file.UTF8String);
    _buffers[file] = buffer ?: (id)NSNull.null;
    return buffer;
}

- (void)attachChannel:(SoundChannel*)channel
{
    channel.buffer = [self bufferForFile:channel.file];
    if (!channel.buffer)
        return;
    channel.player = [AVAudioPlayerNode new];
    channel.speed = [AVAudioUnitVarispeed new];
    channel.gain = 1.0f;
    channel.rate = 1.0f;
    [_engine attachNode:channel.player];
    [_engine attachNode:channel.speed];
    [_engine connect:channel.player to:channel.speed format:channel.buffer.format];
    [_engine connect:channel.speed to:_engine.mainMixerNode format:channel.buffer.format];
    [_channels addObject:channel];
}

- (void)detachChannel:(SoundChannel*)channel
{
    if (!channel.player)
        return;
    [channel.player stop];
    [_engine detachNode:channel.player];
    [_engine detachNode:channel.speed];
    channel.player = nil;
    channel.speed = nil;
    [_channels removeObjectIdenticalTo:channel];
}

- (void)setGain:(float)gain pan:(float)pan rate:(float)rate ofChannel:(SoundChannel*)channel
{
    if (std::fabs(channel.gain - gain) > kGainStep || (gain == 0.0f && channel.gain != 0.0f)) {
        channel.gain = gain;
        channel.player.volume = gain;
    }
    if (std::fabs(channel.pan - pan) > kGainStep) {
        channel.pan = pan;
        channel.player.pan = pan;
    }
    if (std::fabs(channel.rate - rate) > kRateStep) {
        channel.rate = rate;
        channel.speed.rate = rate;
    }
}

- (void)applyState:(SoundChannelState)state gain:(float)gain pan:(float)pan rate:(float)rate toChannel:(SoundChannel*)channel
{
    if (!channel.player || !_engine.running)
        return;
    if (state == SoundChannelPlaying)
        [self setGain:gain pan:pan rate:rate ofChannel:channel];
    if (state == channel.state)
        return;
    if (state == SoundChannelPlaying) {
        if (channel.state == SoundChannelStopped)
            [channel.player scheduleBuffer:channel.buffer atTime:nil options:channel.loops ? AVAudioPlayerNodeBufferLoops : 0 completionHandler:nil];
        [channel.player play];
    } else if (state == SoundChannelStopped) {
        [channel.player stop];
    } else if (channel.state == SoundChannelPlaying) {
        [channel.player pause];
    } else {
        return;
    }
    channel.state = state;
}

- (SoundChannel*)freeEffectForFile:(NSString*)file
{
    AVAudioFormat* format = [self bufferForFile:file].format;
    if (!format)
        return nil;
    for (SoundChannel* effect in _effects) {
        if (effect.state == SoundChannelStopped && [effect.buffer.format isEqual:format]) {
            effect.buffer = [self bufferForFile:file];
            return effect;
        }
    }
    if (_effects.count >= kMaxEffects)
        return nil;
    SoundChannel* effect = [SoundChannel new];
    effect.file = file;
    [self attachChannel:effect];
    [_effects addObject:effect];
    return effect;
}

- (void)playFile:(NSString*)file gain:(float)gain pan:(float)pan rate:(float)rate
{
    if (!_engine.running)
        return;
    SoundChannel* effect = [self freeEffectForFile:file];
    if (!effect)
        return;
    [self setGain:gain pan:pan rate:rate ofChannel:effect];
    effect.state = SoundChannelPlaying;
    __weak SoundChannel* playing = effect;
    [effect.player scheduleBuffer:effect.buffer atTime:nil options:0 completionCallbackType:AVAudioPlayerNodeCompletionDataPlayedBack
                completionHandler:^(AVAudioPlayerNodeCompletionCallbackType) {
                    playing.state = SoundChannelStopped;
                }];
    [effect.player play];
}

- (void)setMasterVolume:(float)volume
{
    _engine.mainMixerNode.outputVolume = volume;
}

- (void)selectDevice:(AudioDeviceID)device
{
    AudioUnit unit = _engine.outputNode.audioUnit;
    AudioDeviceID current = kAudioObjectUnknown;
    UInt32 size = sizeof current;
    AudioUnitGetProperty(unit, kAudioOutputUnitProperty_CurrentDevice, kAudioUnitScope_Global, 0, &current, &size);
    if (current == device)
        return;
    [_engine stop];
    const OSStatus status = AudioUnitSetProperty(unit, kAudioOutputUnitProperty_CurrentDevice, kAudioUnitScope_Global, 0, &device, sizeof device);
    if (status != noErr)
        beamng::log::warning("unable to select the sound device");
    [self start];
}

@end
