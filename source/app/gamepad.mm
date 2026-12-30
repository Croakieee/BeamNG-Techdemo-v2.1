#include "app/gamepad.h"

#include "game/game.h"

#import <GameController/GameController.h>

#include <cmath>

namespace beamng {

namespace {

constexpr const char* kDevice = "xinput";

}

void Gamepad::button(Game& game, const std::string& name, bool pressed)
{
    float& previous = state_[name];
    if ((previous != 0.0f) == pressed)
        return;
    previous = pressed ? 1.0f : 0.0f;
    game.handleDeviceButton(kDevice, name, pressed);
}

void Gamepad::axis(Game& game, const std::string& name, float value)
{
    float& previous = state_[name];
    if (std::fabs(previous - value) < 0.001f)
        return;
    previous = value;
    game.handleDeviceAxis(kDevice, name, value);
}

void Gamepad::update(Game& game)
{
    GCExtendedGamepad* pad = GCController.current.extendedGamepad;
    if (!pad)
        return;
    axis(game, "thumblx", pad.leftThumbstick.xAxis.value);
    axis(game, "thumbly", pad.leftThumbstick.yAxis.value);
    axis(game, "thumbrx", pad.rightThumbstick.xAxis.value);
    axis(game, "thumbry", pad.rightThumbstick.yAxis.value);
    axis(game, "triggerl", pad.leftTrigger.value);
    axis(game, "triggerr", pad.rightTrigger.value);
    button(game, "btn_a", pad.buttonA.pressed);
    button(game, "btn_b", pad.buttonB.pressed);
    button(game, "btn_x", pad.buttonX.pressed);
    button(game, "btn_y", pad.buttonY.pressed);
    button(game, "btn_l", pad.leftShoulder.pressed);
    button(game, "btn_r", pad.rightShoulder.pressed);
    button(game, "btn_lt", pad.leftThumbstickButton.pressed);
    button(game, "btn_rt", pad.rightThumbstickButton.pressed);
    button(game, "btn_back", pad.buttonOptions.pressed);
    button(game, "btn_start", pad.buttonMenu.pressed);
    button(game, "dpadl", pad.dpad.left.pressed);
    button(game, "dpadr", pad.dpad.right.pressed);
    button(game, "dpadu", pad.dpad.up.pressed);
    button(game, "dpadd", pad.dpad.down.pressed);
}

}
