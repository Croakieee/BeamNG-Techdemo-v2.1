#pragma once

#include "game/game_window.h"

#import <AppKit/AppKit.h>

#include <string>
#include <vector>

namespace beamng {

std::string displayName(NSScreen* screen);
NSScreen* screenNamed(const std::string& name);
std::vector<VideoMode> listVideoModes(NSScreen* screen);
int refreshRateOf(NSScreen* screen);

}
