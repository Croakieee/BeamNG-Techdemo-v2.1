#include "app/mac_game_window.h"

#include "app/video_modes.h"

#import <QuartzCore/QuartzCore.h>

#include <algorithm>

namespace beamng {

namespace {

constexpr int kFastestRate = 240;
constexpr NSUInteger kMegabyte = 1024 * 1024;

}

MacGameWindow::MacGameWindow(NSWindow* window, MTKView* view, WebOverlay::MessageHandler handler)
    : window_(window), view_(view), overlay_(window.contentView.bounds, view.device, std::move(handler))
{
    [window.contentView addSubview:overlay_.view()];
    [window makeFirstResponder:overlay_.view()];
    mode_ = videoMode();
}

void MacGameWindow::confirm(const std::string& title, const std::string& question, std::function<void()> accepted)
{
    NSAlert* alert = [NSAlert new];
    alert.messageText = [NSString stringWithUTF8String:title.c_str()];
    alert.informativeText = [NSString stringWithUTF8String:question.c_str()];
    [alert addButtonWithTitle:@"Yes"];
    [alert addButtonWithTitle:@"No"];
    [alert beginSheetModalForWindow:window_ completionHandler:^(NSModalResponse response) {
        if (response == NSAlertFirstButtonReturn)
            accepted();
    }];
}

std::vector<std::string> MacGameWindow::displays() const
{
    std::vector<std::string> names;
    for (NSScreen* screen in NSScreen.screens)
        names.push_back(displayName(screen));
    return names;
}

std::vector<VideoMode> MacGameWindow::videoModes(const std::string& display) const
{
    return listVideoModes(screenNamed(display));
}

VideoMode MacGameWindow::videoMode() const
{
    NSScreen* screen = window_.screen ?: NSScreen.mainScreen;
    const NSSize size = [window_.contentView convertSizeToBacking:window_.contentView.bounds.size];
    VideoMode mode = mode_;
    mode.width = static_cast<int>(size.width);
    mode.height = static_cast<int>(size.height);
    mode.refreshRate = refreshRateOf(screen);
    mode.fullscreen = fullscreen();
    mode.display = displayName(screen);
    return mode;
}

void MacGameWindow::setVideoMode(const VideoMode& mode)
{
    const bool resized = mode.width != mode_.width || mode.height != mode_.height;
    mode_ = mode;
    pacer_.setRefreshRate(std::clamp(mode.refreshRate > 0 ? mode.refreshRate : refreshRateOf(window_.screen), 1, kFastestRate));
    static_cast<CAMetalLayer*>(view_.layer).displaySyncEnabled = mode.verticalSync;
    moveToDisplay();
    if (mode.fullscreen != fullscreen()) {
        if (!changingFullscreen_) {
            changingFullscreen_ = true;
            [window_ toggleFullScreen:nil];
        }
        return;
    }
    if (!mode.fullscreen && resized)
        resizeWindow();
    updateDrawable();
}

void MacGameWindow::balance(double drawingTime)
{
    if (mode_.verticalSync)
        pacer_.adjust(drawingTime);
}

void MacGameWindow::fullscreenChanged()
{
    changingFullscreen_ = false;
    if (!fullscreen() && !mode_.fullscreen)
        resizeWindow();
    mode_.fullscreen = fullscreen();
    updateDrawable();
}

void MacGameWindow::moveToDisplay()
{
    NSScreen* screen = screenNamed(mode_.display);
    if (fullscreen() || !window_.screen || screen == window_.screen)
        return;
    const NSRect area = screen.visibleFrame;
    const NSSize size = window_.frame.size;
    [window_ setFrameOrigin:NSMakePoint(NSMidX(area) - size.width * 0.5, NSMidY(area) - size.height * 0.5)];
}

void MacGameWindow::resizeWindow()
{
    NSScreen* screen = window_.screen ?: NSScreen.mainScreen;
    const NSRect area = screen.visibleFrame;
    const NSSize wanted = [window_.contentView convertSizeFromBacking:NSMakeSize(mode_.width, mode_.height)];
    NSRect frame = [window_ frameRectForContentRect:NSMakeRect(0.0, 0.0, wanted.width, wanted.height)];
    frame.size.width = std::min(frame.size.width, area.size.width);
    frame.size.height = std::min(frame.size.height, area.size.height);
    frame.origin = NSMakePoint(NSMidX(area) - frame.size.width * 0.5, NSMidY(area) - frame.size.height * 0.5);
    [window_ setFrame:frame display:YES];
}

void MacGameWindow::updateDrawable()
{
    const bool scaled = fullscreen() && mode_.width > 0 && mode_.height > 0;
    view_.autoResizeDrawable = !scaled;
    view_.layer.contentsGravity = scaled ? kCAGravityResizeAspect : kCAGravityResize;
    view_.drawableSize = scaled ? CGSizeMake(mode_.width, mode_.height) : [view_ convertSizeToBacking:view_.bounds.size];
    const NSSize area = window_.contentView.bounds.size;
    const double fit = scaled ? std::min(area.width / mode_.width, area.height / mode_.height) : 1.0;
    const NSSize picture = scaled ? NSMakeSize(mode_.width * fit, mode_.height * fit) : area;
    overlay_.view().frame = NSMakeRect((area.width - picture.width) * 0.5, (area.height - picture.height) * 0.5, picture.width, picture.height);
}

int MacGameWindow::videoMemory() const
{
    return static_cast<int>(view_.device.recommendedMaxWorkingSetSize / kMegabyte);
}

}
