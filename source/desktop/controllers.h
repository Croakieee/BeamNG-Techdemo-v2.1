#pragma once

#include "game/input_device.h"

#include <SDL3/SDL_gamepad.h>
#include <SDL3/SDL_joystick.h>

#include <map>
#include <string>
#include <vector>

namespace beamng {

class Game;

class Controllers {
public:
    Controllers() = default;
    ~Controllers();
    Controllers(const Controllers&) = delete;
    Controllers& operator=(const Controllers&) = delete;

    void added(SDL_JoystickID id);
    void removed(SDL_JoystickID id);
    void update(Game& game);

private:
    struct Device {
        SDL_JoystickID id = 0;
        SDL_Joystick* handle = nullptr;
        InputDevice description;
        std::map<std::string, float> state;
        std::string direction;
    };

    void readGamepad(Game& game);
    void readJoystick(Game& game, Device& device);

    SDL_Gamepad* gamepad_ = nullptr;
    std::map<std::string, float> gamepadState_;
    std::vector<Device> devices_;
    bool changed_ = false;
};

}
