#include "game/input_map.h"

#include "torque/interpreter.h"

#include <cmath>
#include <utility>

namespace beamng {

namespace {

std::string deviceClass(const std::string& device)
{
    std::string name = torque::lowerCase(device);
    if (name.compare(0, 8, "joystick") == 0)
        return name;
    while (!name.empty() && name.back() >= '0' && name.back() <= '9')
        name.pop_back();
    return name;
}

std::string bindingKey(const std::string& device, const std::string& action)
{
    return deviceClass(device) + ":" + torque::lowerCase(action);
}

}

void InputMap::registerFunctions(torque::Interpreter& scripts)
{
    scripts.define("ActionMap::bind", [this](const torque::Arguments& a) {
        if (a.size() < 4)
            return std::string{};
        Binding binding;
        binding.make = a.back();
        const std::string flags = a.size() >= 5 ? torque::lowerCase(a[3]) : std::string{};
        binding.inverted = flags.find('i') != std::string::npos;
        binding.ranged = flags.find('r') != std::string::npos;
        if (a.size() >= 6) {
            const std::vector<float> zone = torque::toFloats(a[4]);
            binding.deadZone = zone.size() == 2;
            if (binding.deadZone) {
                binding.deadZoneLow = zone[0];
                binding.deadZoneHigh = zone[1];
            }
        }
        bindings_[bindingKey(a[1], a[2])] = binding;
        return std::string{};
    });
    const auto defineCommand = [&](const std::string& name, Target target) {
        scripts.define("ActionMap::" + name, [this, target](const torque::Arguments& a) {
            if (a.size() >= 4)
                bindings_[bindingKey(a[1], a[2])] = {target, a[3], a.size() > 4 ? a[4] : std::string{}};
            return std::string{};
        });
    };
    defineCommand("bindCmd", Target::Script);
    defineCommand("bindVLuaCmd", Target::VehicleLua);
    defineCommand("bindSLuaCmd", Target::SystemLua);
    scripts.define("ActionMap::unbindDevice", [this](const torque::Arguments& a) {
        const std::string prefix = deviceClass(a.size() > 1 ? a[1] : std::string{}) + ":";
        for (auto entry = bindings_.begin(); entry != bindings_.end();)
            entry = entry->first.compare(0, prefix.size(), prefix) == 0 ? bindings_.erase(entry) : std::next(entry);
        return std::string("1");
    });
    for (const char* name : {"push", "pop", "save"})
        scripts.define(std::string("ActionMap::") + name, [](const torque::Arguments&) { return std::string{}; });
}

void InputMap::trigger(const Binding& binding, float value, int inputType)
{
    if (binding.target == Target::Function) {
        run(Target::Script, binding.make + "(" + torque::fromNumber(value) + ", " + std::to_string(inputType) + ");");
        return;
    }
    const std::string& code = value != 0.0f ? binding.make : binding.release;
    if (!code.empty())
        run(binding.target, code);
}

void InputMap::press(const std::string& device, const std::string& modifiers, const std::string& key)
{
    const std::string held = bindingKey(device, key);
    if (pressed_.count(held) != 0)
        return;
    auto found = bindings_.find(bindingKey(device, modifiers.empty() ? key : modifiers + " " + key));
    if (found == bindings_.end() && modifiers == "shift")
        found = bindings_.find(held);
    if (found == bindings_.end())
        return;
    const Binding binding = found->second;
    pressed_[held] = binding;
    trigger(binding, 1.0f, deviceClass(device) == "keyboard" ? 0 : 1);
}

void InputMap::release(const std::string& device, const std::string& key)
{
    const auto found = pressed_.find(bindingKey(device, key));
    if (found == pressed_.end())
        return;
    const Binding binding = std::exchange(found->second, {});
    pressed_.erase(found);
    trigger(binding, 0.0f, deviceClass(device) == "keyboard" ? 0 : 1);
}

void InputMap::releaseAll()
{
    const std::map<std::string, Binding> held = std::exchange(pressed_, {});
    for (const auto& [key, binding] : held)
        trigger(binding, 0.0f, key.compare(0, 9, "keyboard:") == 0 ? 0 : 1);
}

void InputMap::moveAxis(const std::string& device, const std::string& axis, float value)
{
    const auto found = bindings_.find(bindingKey(device, axis));
    if (found == bindings_.end())
        return;
    const Binding& binding = found->second;
    if (binding.ranged)
        value = (value + 1.0f) * 0.5f;
    if (binding.inverted)
        value = binding.ranged ? 1.0f - value : -value;
    if (binding.deadZone) {
        if (value > binding.deadZoneLow && value < binding.deadZoneHigh)
            value = 0.0f;
        else if (value > 0.0f)
            value = (value - binding.deadZoneHigh) / (1.0f - binding.deadZoneHigh);
        else
            value = (value - binding.deadZoneLow) / (1.0f + binding.deadZoneLow);
    }
    trigger(binding, value, 1);
}

}
