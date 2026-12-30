#pragma once

#import <AppKit/AppKit.h>

typedef void (^DisplayTimerHandler)(CFTimeInterval nextRefresh);

@interface DisplayTimer : NSObject
- (instancetype)initWithView:(NSView*)view handler:(DisplayTimerHandler)handler;
- (void)setFramesPerSecond:(int)framesPerSecond;
- (void)stop;
@end
