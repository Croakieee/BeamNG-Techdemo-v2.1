#include "app/video_modes.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <set>
#include <tuple>

namespace beamng {

namespace {

constexpr int kDefaultRefreshRate = 60;
constexpr int kSmallestWidth = 800;
constexpr int kSmallestHeight = 500;

CGDirectDisplayID displayOf(NSScreen* screen)
{
    return [screen.deviceDescription[@"NSScreenNumber"] unsignedIntValue];
}

int refreshRateOf(CGDisplayModeRef mode)
{
    const double rate = CGDisplayModeGetRefreshRate(mode);
    return rate > 0.0 ? static_cast<int>(std::lround(rate)) : kDefaultRefreshRate;
}

}

std::string displayName(NSScreen* screen)
{
    return screen.localizedName.UTF8String ?: "";
}

NSScreen* screenNamed(const std::string& name)
{
    for (NSScreen* screen in NSScreen.screens) {
        if (displayName(screen) == name)
            return screen;
    }
    return NSScreen.mainScreen;
}

int refreshRateOf(NSScreen* screen)
{
    CGDisplayModeRef mode = CGDisplayCopyDisplayMode(displayOf(screen));
    if (!mode)
        return kDefaultRefreshRate;
    const int rate = refreshRateOf(mode);
    CGDisplayModeRelease(mode);
    return rate;
}

std::vector<VideoMode> listVideoModes(NSScreen* screen)
{
    NSDictionary* options = @{(__bridge NSString*)kCGDisplayShowDuplicateLowResolutionModes : @YES};
    NSArray* modes = CFBridgingRelease(CGDisplayCopyAllDisplayModes(displayOf(screen), (__bridge CFDictionaryRef)options));
    std::set<std::tuple<int, int, int>> unique;
    for (id entry in modes) {
        CGDisplayModeRef mode = (__bridge CGDisplayModeRef)entry;
        const int width = static_cast<int>(CGDisplayModeGetPixelWidth(mode));
        const int height = static_cast<int>(CGDisplayModeGetPixelHeight(mode));
        if (width >= kSmallestWidth && height >= kSmallestHeight)
            unique.insert({width, height, refreshRateOf(mode)});
    }
    std::vector<VideoMode> result;
    for (const auto& [width, height, rate] : unique) {
        VideoMode mode;
        mode.width = width;
        mode.height = height;
        mode.refreshRate = rate;
        result.push_back(mode);
    }
    return result;
}

}
