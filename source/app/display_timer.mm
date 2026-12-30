#import "app/display_timer.h"

#import <CoreVideo/CoreVideo.h>
#import <QuartzCore/QuartzCore.h>

#include <atomic>

namespace {

constexpr double kEarlyShare = 0.75;

double secondsOf(uint64_t hostTime)
{
    return static_cast<double>(hostTime) / CVGetHostClockFrequency();
}

}

@implementation DisplayTimer {
    DisplayTimerHandler _handler;
    id _systemLink;
    CVDisplayLinkRef _videoLink;
    std::atomic<bool> _waiting;
    int _framesPerSecond;
    CFTimeInterval _previousRefresh;
}

- (instancetype)initWithView:(NSView*)view handler:(DisplayTimerHandler)handler
{
    self = [super init];
    _handler = [handler copy];
    if (@available(macOS 14.0, *)) {
        CADisplayLink* link = [view displayLinkWithTarget:self selector:@selector(refresh:)];
        _systemLink = link;
        NSThread* thread = [[NSThread alloc] initWithBlock:^{
            [link addToRunLoop:NSRunLoop.currentRunLoop forMode:NSDefaultRunLoopMode];
            CFRunLoopRun();
        }];
        thread.qualityOfService = NSQualityOfServiceUserInteractive;
        [thread start];
    } else {
        [self startVideoLink];
    }
    return self;
}

- (void)startVideoLink
{
    CVDisplayLinkCreateWithActiveCGDisplays(&_videoLink);
    __weak DisplayTimer* weakSelf = self;
    CVDisplayLinkSetOutputHandler(_videoLink, ^CVReturn(CVDisplayLinkRef, const CVTimeStamp*, const CVTimeStamp* output, CVOptionFlags, CVOptionFlags*) {
        [weakSelf requestFrame:secondsOf(output->hostTime)];
        return kCVReturnSuccess;
    });
    CVDisplayLinkStart(_videoLink);
}

- (void)requestFrame:(CFTimeInterval)nextRefresh
{
    if (_waiting.exchange(true))
        return;
    dispatch_async(dispatch_get_main_queue(), ^{
        self->_waiting = false;
        [self pass:nextRefresh];
    });
}

- (void)refresh:(CADisplayLink*)link API_AVAILABLE(macos(14.0))
{
    [self requestFrame:link.targetTimestamp];
}

- (void)pass:(CFTimeInterval)nextRefresh
{
    if (nextRefresh - _previousRefresh < kEarlyShare / _framesPerSecond)
        return;
    _previousRefresh = nextRefresh;
    _handler(nextRefresh);
}

- (void)setFramesPerSecond:(int)framesPerSecond
{
    _framesPerSecond = framesPerSecond;
}

- (void)stop
{
    [_systemLink invalidate];
    _systemLink = nil;
    if (_videoLink) {
        CVDisplayLinkStop(_videoLink);
        CVDisplayLinkRelease(_videoLink);
        _videoLink = nullptr;
    }
}

@end
