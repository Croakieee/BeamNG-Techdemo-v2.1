#import "app/app_delegate.h"

#include "app/display_timer.h"
#include "app/gamepad.h"
#include "app/joysticks.h"
#include "app/key_names.h"
#include "app/mac_game_window.h"
#include "audio/mac_audio_output.h"
#include "game/game.h"
#include "render/metal_renderer.h"

#import <MetalKit/MetalKit.h>

#include <algorithm>
#include <cmath>
#include <memory>
#include <utility>

namespace {

NSString* appName()
{
    return [NSBundle.mainBundle objectForInfoDictionaryKey:@"CFBundleName"];
}

constexpr NSSize kWindowSize{1280.0, 720.0};
constexpr NSSize kSmallestWindow{800.0, 500.0};
constexpr float kWheelStep = 0.02f;

}

@interface GameNSWindow : NSWindow
@end

@implementation GameNSWindow

- (void)keyDown:(NSEvent*)event
{
}

- (void)cancelOperation:(id)sender
{
}

@end

@interface AppDelegate () <MTKViewDelegate, NSWindowDelegate>
@end

@implementation AppDelegate {
    NSWindow* _window;
    MTKView* _view;
    DisplayTimer* _timer;
    CFTimeInterval _nextRefresh;
    CFTimeInterval _lastFrame;
    std::unique_ptr<beamng::MetalRenderer> _renderer;
    std::unique_ptr<beamng::MacAudioOutput> _audio;
    std::unique_ptr<beamng::MacGameWindow> _gameWindow;
    std::unique_ptr<beamng::Game> _game;
    beamng::Gamepad _gamepad;
    std::unique_ptr<beamng::Joysticks> _joysticks;
}

- (void)applicationDidFinishLaunching:(NSNotification*)notification
{
    id<MTLDevice> device = MTLCreateSystemDefaultDevice();
    if (!device) {
        NSAlert* alert = [NSAlert new];
        alert.messageText = @"This Mac has no Metal graphics support.";
        [alert runModal];
        [NSApp terminate:nil];
        return;
    }
    [self createMenu];
    [self createWindowWithDevice:device];
    _renderer = std::make_unique<beamng::MetalRenderer>(_view, NSBundle.mainBundle.resourcePath.UTF8String + std::string("/shaders"));
    _audio = std::make_unique<beamng::MacAudioOutput>();
    __weak AppDelegate* weakSelf = self;
    _gameWindow = std::make_unique<beamng::MacGameWindow>(_window, _view, [weakSelf](const std::string& kind, const std::string& text) {
        [weakSelf receiveMessage:kind text:text];
    });
    _game = std::make_unique<beamng::Game>(*_gameWindow, *_audio);
    _game->start();
    [self watchInput];
    _lastFrame = CACurrentMediaTime();
    _view.delegate = self;
    _timer = [[DisplayTimer alloc] initWithView:_view handler:^(CFTimeInterval nextRefresh) {
        [weakSelf showFrame:nextRefresh];
    }];
    [_timer setFramesPerSecond:_gameWindow->framesPerSecond()];
    [_window makeKeyAndOrderFront:nil];
    [NSApp activateIgnoringOtherApps:YES];
}

- (void)createWindowWithDevice:(id<MTLDevice>)device
{
    const NSRect frame = NSMakeRect(0.0, 0.0, kWindowSize.width, kWindowSize.height);
    const NSWindowStyleMask style = NSWindowStyleMaskTitled | NSWindowStyleMaskClosable | NSWindowStyleMaskMiniaturizable | NSWindowStyleMaskResizable;
    _window = [[GameNSWindow alloc] initWithContentRect:frame styleMask:style backing:NSBackingStoreBuffered defer:NO];
    _window.title = appName();
    _window.releasedWhenClosed = NO;
    _window.minSize = kSmallestWindow;
    _window.collectionBehavior = NSWindowCollectionBehaviorFullScreenPrimary;
    _window.backgroundColor = NSColor.blackColor;
    _window.delegate = self;
    _window.acceptsMouseMovedEvents = YES;
    _joysticks = std::make_unique<beamng::Joysticks>();
    [_window center];
    _view = [[MTKView alloc] initWithFrame:frame device:device];
    _view.autoresizingMask = NSViewWidthSizable | NSViewHeightSizable;
    _view.paused = YES;
    _view.enableSetNeedsDisplay = NO;
    CGColorSpaceRef colorSpace = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
    _view.colorspace = colorSpace;
    CGColorSpaceRelease(colorSpace);
    NSView* content = [[NSView alloc] initWithFrame:frame];
    [content addSubview:_view];
    _window.contentView = content;
}

- (void)createMenu
{
    NSMenu* bar = [NSMenu new];
    NSMenuItem* appItem = [bar addItemWithTitle:@"" action:nil keyEquivalent:@""];
    NSMenu* appMenu = [NSMenu new];
    [appMenu addItemWithTitle:[@"About " stringByAppendingString:appName()] action:@selector(orderFrontStandardAboutPanel:) keyEquivalent:@""];
    [appMenu addItem:NSMenuItem.separatorItem];
    [appMenu addItemWithTitle:[@"Hide " stringByAppendingString:appName()] action:@selector(hide:) keyEquivalent:@"h"];
    [appMenu addItemWithTitle:[@"Quit " stringByAppendingString:appName()] action:@selector(terminate:) keyEquivalent:@"q"];
    appItem.submenu = appMenu;
    NSMenuItem* windowItem = [bar addItemWithTitle:@"" action:nil keyEquivalent:@""];
    NSMenu* windowMenu = [[NSMenu alloc] initWithTitle:@"Window"];
    [windowMenu addItemWithTitle:@"Minimize" action:@selector(performMiniaturize:) keyEquivalent:@"m"];
    NSMenuItem* fullscreen = [windowMenu addItemWithTitle:@"Toggle Full Screen" action:@selector(toggleFullScreen:) keyEquivalent:@"f"];
    fullscreen.keyEquivalentModifierMask = NSEventModifierFlagCommand | NSEventModifierFlagControl;
    windowItem.submenu = windowMenu;
    NSApp.mainMenu = bar;
}

- (void)receiveMessage:(const std::string&)kind text:(const std::string&)text
{
    if (kind == "zoom")
        _game->handleZoom(static_cast<float>(std::atof(text.c_str())) * kWheelStep);
    else
        _game->handlePageMessage(kind, text);
}

- (void)watchInput
{
    __weak AppDelegate* weakSelf = self;
    const NSEventMask mask = NSEventMaskKeyDown | NSEventMaskKeyUp | NSEventMaskFlagsChanged | NSEventMaskRightMouseDown | NSEventMaskRightMouseDragged
                           | NSEventMaskMouseMoved | NSEventMaskLeftMouseDown | NSEventMaskLeftMouseDragged;
    [NSEvent addLocalMonitorForEventsMatchingMask:mask handler:^NSEvent*(NSEvent* event) { return [weakSelf handleEvent:event]; }];
}

- (NSEvent*)handleEvent:(NSEvent*)event
{
    if (event.window != _window)
        return event;
    if (event.type == NSEventTypeMouseMoved || event.type == NSEventTypeLeftMouseDown || event.type == NSEventTypeLeftMouseDragged) {
        _gameWindow->pointerUsed(CACurrentMediaTime());
        return event;
    }
    if (event.type == NSEventTypeRightMouseDown || event.type == NSEventTypeRightMouseDragged) {
        if (!_game->playing())
            return event;
        if (event.type == NSEventTypeRightMouseDragged)
            _game->handleMouseLook(static_cast<float>(event.deltaX), static_cast<float>(event.deltaY));
        return nil;
    }
    const std::string key = beamng::keyName(event.keyCode);
    if (event.type == NSEventTypeFlagsChanged) {
        const NSEventModifierFlags flag = key.find("shift") != std::string::npos ? NSEventModifierFlagShift
                                        : key.find("control") != std::string::npos ? NSEventModifierFlagControl : NSEventModifierFlagOption;
        if (!key.empty())
            _game->handleKey({}, key, (event.modifierFlags & flag) != 0);
        return event;
    }
    if ((event.modifierFlags & NSEventModifierFlagCommand) != 0)
        return event;
    if (key == "escape")
        _gameWindow->pointerUsed(CACurrentMediaTime());
    if (event.type == NSEventTypeKeyUp || !_gameWindow->editingText()) {
        if (!event.ARepeat)
            _game->handleKey(beamng::modifierNames(event.modifierFlags), key, event.type == NSEventTypeKeyDown);
    }
    return event;
}

- (void)showFrame:(CFTimeInterval)nextRefresh
{
    _nextRefresh = nextRefresh;
    [_view draw];
    [_timer setFramesPerSecond:_gameWindow->framesPerSecond()];
}

- (void)drawInMTKView:(MTKView*)view
{
    if (_gameWindow->holdFrame(_renderer->waitingTime()))
        return;
    const CFTimeInterval now = CACurrentMediaTime();
    const double measured = now - std::exchange(_lastFrame, now);
    beamng::FramePlan plan{measured, 0.0};
    if (_gameWindow->verticalSync())
        plan = _gameWindow->planFrame(_nextRefresh);
    _gamepad.update(*_game);
    _joysticks->update(*_game);
    _game->update(static_cast<float>(plan.duration));
    _gameWindow->flush(_game->playing(), now);
    _renderer->draw(*_game, view, {plan.showAt, _gameWindow->renderScale(), _gameWindow->pictures()});
    _gameWindow->balance(_renderer->drawingTime());
}

- (void)mtkView:(MTKView*)view drawableSizeWillChange:(CGSize)size
{
}

- (void)windowDidResignKey:(NSNotification*)notification
{
    _game->releaseKeys();
}

- (void)windowDidEnterFullScreen:(NSNotification*)notification
{
    _gameWindow->fullscreenChanged();
}

- (void)windowDidExitFullScreen:(NSNotification*)notification
{
    _gameWindow->fullscreenChanged();
}

- (void)windowDidChangeOcclusionState:(NSNotification*)notification
{
    _audio->setPaused((_window.occlusionState & NSWindowOcclusionStateVisible) == 0);
}

- (BOOL)applicationShouldTerminateAfterLastWindowClosed:(NSApplication*)sender
{
    return YES;
}

- (void)applicationWillTerminate:(NSNotification*)notification
{
    [_timer stop];
    _view.delegate = nil;
    _window.delegate = nil;
    _game->saveSettings();
    _game.reset();
}

@end
