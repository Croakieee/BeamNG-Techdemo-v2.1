#pragma once

#include <SDL3/SDL_events.h>

#include <string>

namespace beamng {

std::string keyName(SDL_Scancode key);
int pageKeyCode(SDL_Scancode key);
std::string modifierNames(SDL_Keymod modifiers);

}
