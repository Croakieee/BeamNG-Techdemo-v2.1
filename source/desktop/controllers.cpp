#include "desktop/controllers.h"

#include "desktop/axis_names.h"
#include "game/game.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace beamng {

namespace {

constexpr const char* kGamepad = "xinput";
constexpr float kSmallestMove = 0.0005f;
constexpr float kAxisRange = 32767.0f;

using State = std::map<std::string, float>;

void sendAxis(Game& game, State& state, const std::string& device, const std::string& name, float value)
{
    float& previous = state[name];
    if (std::fabs(previous - value) < kSmallestMove)
        return;
    previous = value;
    game.handleDeviceAxis(device, name, value);
}

void sendButton(Game& game, State& state, const std::string& device, const std::string& name, bool pressed)
{
    const float value = pressed ? 1.0f : 0.0f;
    if (std::exchange(state[name], value) != value)
        game.handleDeviceButton(device, name, pressed);
}

float axisValue(Sint16 value)
{
    return std::max(static_cast<float>(value) / kAxisRange, -1.0f);
}

std::string directionName(Uint8 hat)
{
    if ((hat & SDL_HAT_UP) != 0)
        return "upov";
    if ((hat & SDL_HAT_DOWN) != 0)
        return "dpov";
    if ((hat & SDL_HAT_RIGHT) != 0)
        return "rpov";
    return (hat & SDL_HAT_LEFT) != 0 ? "lpov" : "";
}

}

Controllers::~Controllers()
{
    SDL_CloseGamepad(gamepad_);
    for (const Device& device : devices_)
        SDL_CloseJoystick(device.handle);
}

void Controllers::added(SDL_JoystickID id)
{
    if (SDL_IsGamepad(id)) {
        if (!gamepad_)
            gamepad_ = SDL_OpenGamepad(id);
        return;
    }
    const bool known = std::any_of(devices_.begin(), devices_.end(), [id](const Device& device) { return device.id == id; });
    SDL_Joystick* handle = known ? nullptr : SDL_OpenJoystick(id);
    if (!handle)
        return;
    Device device;
    device.id = id;
    device.handle = handle;
    const char* name = SDL_GetJoystickName(handle);
    device.description.productName = name ? name : "Joystick";
    device.description.vendor = SDL_GetJoystickVendor(handle);
    device.description.product = SDL_GetJoystickProduct(handle);
    device.description.buttonCount = SDL_GetNumJoystickButtons(handle);
    device.description.hasPointOfView = SDL_GetNumJoystickHats(handle) > 0;
    const char* path = SDL_GetJoystickPath(handle);
    device.description.axes = axisNames(path ? path : "", SDL_GetNumJoystickAxes(handle));
    devices_.push_back(std::move(device));
    changed_ = true;
}

void Controllers::removed(SDL_JoystickID id)
{
    if (gamepad_ && SDL_GetGamepadID(gamepad_) == id) {
        SDL_CloseGamepad(std::exchange(gamepad_, nullptr));
        return;
    }
    const auto device = std::find_if(devices_.begin(), devices_.end(), [id](const Device& candidate) { return candidate.id == id; });
    if (device == devices_.end())
        return;
    SDL_CloseJoystick(device->handle);
    devices_.erase(device);
    changed_ = true;
}

void Controllers::readGamepad(Game& game)
{
    const auto axis = [&](const char* name, SDL_GamepadAxis source, float direction) {
        sendAxis(game, gamepadState_, kGamepad, name, axisValue(SDL_GetGamepadAxis(gamepad_, source)) * direction);
    };
    const auto button = [&](const char* name, SDL_GamepadButton source) {
        sendButton(game, gamepadState_, kGamepad, name, SDL_GetGamepadButton(gamepad_, source));
    };
    axis("thumblx", SDL_GAMEPAD_AXIS_LEFTX, 1.0f);
    axis("thumbly", SDL_GAMEPAD_AXIS_LEFTY, -1.0f);
    axis("thumbrx", SDL_GAMEPAD_AXIS_RIGHTX, 1.0f);
    axis("thumbry", SDL_GAMEPAD_AXIS_RIGHTY, -1.0f);
    axis("triggerl", SDL_GAMEPAD_AXIS_LEFT_TRIGGER, 1.0f);
    axis("triggerr", SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, 1.0f);
    button("btn_a", SDL_GAMEPAD_BUTTON_SOUTH);
    button("btn_b", SDL_GAMEPAD_BUTTON_EAST);
    button("btn_x", SDL_GAMEPAD_BUTTON_WEST);
    button("btn_y", SDL_GAMEPAD_BUTTON_NORTH);
    button("btn_l", SDL_GAMEPAD_BUTTON_LEFT_SHOULDER);
    button("btn_r", SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER);
    button("btn_lt", SDL_GAMEPAD_BUTTON_LEFT_STICK);
    button("btn_rt", SDL_GAMEPAD_BUTTON_RIGHT_STICK);
    button("btn_back", SDL_GAMEPAD_BUTTON_BACK);
    button("btn_start", SDL_GAMEPAD_BUTTON_START);
    button("dpadl", SDL_GAMEPAD_BUTTON_DPAD_LEFT);
    button("dpadr", SDL_GAMEPAD_BUTTON_DPAD_RIGHT);
    button("dpadu", SDL_GAMEPAD_BUTTON_DPAD_UP);
    button("dpadd", SDL_GAMEPAD_BUTTON_DPAD_DOWN);
}

void Controllers::readJoystick(Game& game, Device& device)
{
    const std::string& name = device.description.name;
    for (std::size_t i = 0; i < device.description.axes.size(); ++i)
        sendAxis(game, device.state, name, device.description.axes[i], axisValue(SDL_GetJoystickAxis(device.handle, static_cast<int>(i))));
    for (int i = 0; i < device.description.buttonCount; ++i)
        sendButton(game, device.state, name, "button" + std::to_string(i), SDL_GetJoystickButton(device.handle, i));
    if (!device.description.hasPointOfView)
        return;
    const std::string direction = directionName(SDL_GetJoystickHat(device.handle, 0));
    if (direction == device.direction)
        return;
    if (!device.direction.empty())
        game.handleDeviceButton(name, device.direction, false);
    if (!direction.empty())
        game.handleDeviceButton(name, direction, true);
    device.direction = direction;
}

void Controllers::update(Game& game)
{
    if (std::exchange(changed_, false)) {
        std::vector<InputDevice> descriptions;
        for (std::size_t i = 0; i < devices_.size(); ++i) {
            devices_[i].description.name = "joystick" + std::to_string(i);
            descriptions.push_back(devices_[i].description);
        }
        game.setInputDevices(descriptions);
    }
    if (gamepad_)
        readGamepad(game);
    for (Device& device : devices_)
        readJoystick(game, device);
}

}
