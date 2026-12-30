#pragma once

#import <AVFoundation/AVFoundation.h>
#import <CoreAudio/CoreAudio.h>

typedef NS_ENUM(NSInteger, SoundChannelState) {
    SoundChannelStopped,
    SoundChannelPlaying,
    SoundChannelPaused,
};

@interface SoundChannel : NSObject
@property(nonatomic, copy) NSString* file;
@property(nonatomic) BOOL loops;
@end

@interface SoundMixer : NSObject
- (void)start;
- (void)stop;
- (void)attachChannel:(SoundChannel*)channel;
- (void)detachChannel:(SoundChannel*)channel;
- (void)applyState:(SoundChannelState)state gain:(float)gain pan:(float)pan rate:(float)rate toChannel:(SoundChannel*)channel;
- (void)playFile:(NSString*)file gain:(float)gain pan:(float)pan rate:(float)rate;
- (void)setMasterVolume:(float)volume;
- (void)selectDevice:(AudioDeviceID)device;
@end
