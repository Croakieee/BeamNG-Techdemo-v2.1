#include "app/joysticks.h"

#include "game/game.h"

#import <Foundation/Foundation.h>
#import <GameController/GameController.h>

#include <algorithm>
#include <cmath>

namespace beamng {

namespace {

constexpr int kDirectionsWithDiagonals = 8;
constexpr float kSmallestMove = 0.0005f;

const std::map<std::uint32_t, std::string>& axisNames()
{
    static const std::map<std::uint32_t, std::string> names{
        {kHIDUsage_GD_X, "xaxis"},   {kHIDUsage_GD_Y, "yaxis"},   {kHIDUsage_GD_Z, "zaxis"},       {kHIDUsage_GD_Rx, "rxaxis"},
        {kHIDUsage_GD_Ry, "ryaxis"}, {kHIDUsage_GD_Rz, "rzaxis"}, {kHIDUsage_GD_Slider, "slider"}, {kHIDUsage_GD_Dial, "slider1"}};
    return names;
}

int numberProperty(IOHIDDeviceRef handle, CFStringRef key)
{
    return [(__bridge NSNumber*)IOHIDDeviceGetProperty(handle, key) intValue];
}

CFIndex currentValue(IOHIDDeviceRef handle, IOHIDElementRef element, CFIndex fallback)
{
    IOHIDValueRef value = nullptr;
    if (IOHIDDeviceGetValue(handle, element, &value) != kIOReturnSuccess || !value)
        return fallback;
    return IOHIDValueGetIntegerValue(value);
}

}

Joysticks::Joysticks() : manager_(IOHIDManagerCreate(kCFAllocatorDefault, kIOHIDOptionsTypeNone))
{
    NSMutableArray* wanted = [NSMutableArray array];
    for (const int usage : {kHIDUsage_GD_Joystick, kHIDUsage_GD_GamePad, kHIDUsage_GD_MultiAxisController})
        [wanted addObject:@{@kIOHIDDeviceUsagePageKey : @(kHIDPage_GenericDesktop), @kIOHIDDeviceUsageKey : @(usage)}];
    IOHIDManagerSetDeviceMatchingMultiple(manager_, (__bridge CFArrayRef)wanted);
    IOHIDManagerRegisterDeviceMatchingCallback(manager_, connected, this);
    IOHIDManagerRegisterDeviceRemovalCallback(manager_, disconnected, this);
    IOHIDManagerScheduleWithRunLoop(manager_, CFRunLoopGetMain(), kCFRunLoopCommonModes);
    IOHIDManagerOpen(manager_, kIOHIDOptionsTypeNone);
}

Joysticks::~Joysticks()
{
    IOHIDManagerUnscheduleFromRunLoop(manager_, CFRunLoopGetMain(), kCFRunLoopCommonModes);
    IOHIDManagerClose(manager_, kIOHIDOptionsTypeNone);
    CFRelease(manager_);
}

void Joysticks::connected(void* context, IOReturn, void*, IOHIDDeviceRef handle)
{
    static_cast<Joysticks*>(context)->add(handle);
}

void Joysticks::disconnected(void* context, IOReturn, void*, IOHIDDeviceRef handle)
{
    auto& self = *static_cast<Joysticks*>(context);
    const auto removed = std::remove_if(self.devices_.begin(), self.devices_.end(), [handle](const Device& device) { return device.handle == handle; });
    self.changed_ = self.changed_ || removed != self.devices_.end();
    self.devices_.erase(removed, self.devices_.end());
}

void Joysticks::add(IOHIDDeviceRef handle)
{
    if ([GCController supportsHIDDevice:handle])
        return;
    Device device;
    device.handle = handle;
    NSString* product = (__bridge NSString*)IOHIDDeviceGetProperty(handle, CFSTR(kIOHIDProductKey));
    device.description.productName = product ? product.UTF8String : "Joystick";
    device.description.vendor = numberProperty(handle, CFSTR(kIOHIDVendorIDKey));
    device.description.product = numberProperty(handle, CFSTR(kIOHIDProductIDKey));

    NSArray* elements = CFBridgingRelease(IOHIDDeviceCopyMatchingElements(handle, nullptr, kIOHIDOptionsTypeNone));
    for (id item in elements) {
        const auto element = (__bridge IOHIDElementRef)item;
        const std::uint32_t page = IOHIDElementGetUsagePage(element);
        const std::uint32_t usage = IOHIDElementGetUsage(element);
        const IOHIDElementType type = IOHIDElementGetType(element);
        if (type != kIOHIDElementTypeInput_Misc && type != kIOHIDElementTypeInput_Axis && type != kIOHIDElementTypeInput_Button)
            continue;
        Control control{element, {}, IOHIDElementGetLogicalMin(element), IOHIDElementGetLogicalMax(element), 0.0f};
        if (page == kHIDPage_Button) {
            control.name = "button" + std::to_string(device.buttons.size());
            device.buttons.push_back(control);
        } else if (page == kHIDPage_GenericDesktop && usage == kHIDUsage_GD_Hatswitch) {
            device.pointOfView = control;
        } else if (page == kHIDPage_GenericDesktop && control.high > control.low) {
            const auto name = axisNames().find(usage);
            const bool known = name == axisNames().end()
                            || std::any_of(device.axes.begin(), device.axes.end(), [&](const Control& axis) { return axis.name == name->second; });
            if (known)
                continue;
            control.name = name->second;
            device.axes.push_back(control);
        }
    }
    for (const Control& axis : device.axes)
        device.description.axes.push_back(axis.name);
    device.description.buttonCount = static_cast<int>(device.buttons.size());
    device.description.hasPointOfView = device.pointOfView.element != nullptr;
    devices_.push_back(std::move(device));
    changed_ = true;
}

void Joysticks::readPointOfView(Game& game, Device& device)
{
    const Control& control = device.pointOfView;
    if (!control.element)
        return;
    const CFIndex value = currentValue(device.handle, control.element, control.high + 1);
    std::string direction;
    if (value >= control.low && value <= control.high) {
        const CFIndex count = control.high - control.low + 1;
        const CFIndex step = (value - control.low) * kDirectionsWithDiagonals / count;
        constexpr const char* kNames[] = {"upov", "upov", "rpov", "rpov", "dpov", "dpov", "lpov", "lpov"};
        direction = kNames[step];
    }
    if (direction == device.direction)
        return;
    if (!device.direction.empty())
        game.handleDeviceButton(device.description.name, device.direction, false);
    if (!direction.empty())
        game.handleDeviceButton(device.description.name, direction, true);
    device.direction = direction;
}

void Joysticks::read(Game& game, Device& device)
{
    for (Control& axis : device.axes) {
        const CFIndex middle = (axis.low + axis.high) / 2;
        const auto offset = static_cast<float>(currentValue(device.handle, axis.element, middle) - axis.low);
        const float value = offset / static_cast<float>(axis.high - axis.low) * 2.0f - 1.0f;
        if (std::fabs(value - axis.value) < kSmallestMove)
            continue;
        axis.value = value;
        game.handleDeviceAxis(device.description.name, axis.name, value);
    }
    for (Control& button : device.buttons) {
        const float value = currentValue(device.handle, button.element, button.low) > button.low ? 1.0f : 0.0f;
        if (value == button.value)
            continue;
        button.value = value;
        game.handleDeviceButton(device.description.name, button.name, value != 0.0f);
    }
    readPointOfView(game, device);
}

void Joysticks::update(Game& game)
{
    if (std::exchange(changed_, false)) {
        std::vector<InputDevice> descriptions;
        for (std::size_t i = 0; i < devices_.size(); ++i) {
            devices_[i].description.name = "joystick" + std::to_string(i);
            descriptions.push_back(devices_[i].description);
        }
        game.setInputDevices(descriptions);
    }
    for (Device& device : devices_)
        read(game, device);
}

}
