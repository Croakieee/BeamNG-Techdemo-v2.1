#pragma once

#import <AppKit/AppKit.h>

#include <string>

namespace beamng {

std::string keyName(unsigned short keyCode);
std::string modifierNames(NSEventModifierFlags flags);

}
