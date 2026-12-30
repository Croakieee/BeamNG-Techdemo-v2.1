#pragma once

#include "game/input_device.h"

#import <IOKit/hid/IOHIDLib.h>

#include <map>
#include <memory>
#include <string>
#include <vector>

namespace beamng {

class Game;

class Joysticks {
public:
    Joysticks();
    ~Joysticks();
    Joysticks(const Joysticks&) = delete;
    Joysticks& operator=(const Joysticks&) = delete;

    void update(Game& game);

private:
    struct Control {
        IOHIDElementRef element = nullptr;
        std::string name;
        CFIndex low = 0;
        CFIndex high = 1;
        float value = 0.0f;
    };

    struct Device {
        IOHIDDeviceRef handle = nullptr;
        InputDevice description;
        std::vector<Control> axes;
        std::vector<Control> buttons;
        Control pointOfView;
        std::string direction;
    };

    static void connected(void* context, IOReturn result, void* sender, IOHIDDeviceRef handle);
    static void disconnected(void* context, IOReturn result, void* sender, IOHIDDeviceRef handle);
    void add(IOHIDDeviceRef handle);
    void read(Game& game, Device& device);
    void readPointOfView(Game& game, Device& device);

    IOHIDManagerRef manager_ = nullptr;
    std::vector<Device> devices_;
    bool changed_ = false;
};

}
