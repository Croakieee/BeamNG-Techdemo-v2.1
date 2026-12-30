#pragma once

#include <functional>
#include <map>
#include <string>
#include <vector>

namespace beamng::torque {
class Interpreter;
}

namespace beamng {

class InputMap {
public:
    enum class Target { Function, Script, VehicleLua, SystemLua };

    struct Binding {
        Target target = Target::Function;
        std::string make;
        std::string release;
        bool inverted = false;
        bool ranged = false;
        bool deadZone = false;
        float deadZoneLow = 0.0f;
        float deadZoneHigh = 0.0f;
    };

    void registerFunctions(torque::Interpreter& scripts);
    void press(const std::string& device, const std::string& modifiers, const std::string& key);
    void release(const std::string& device, const std::string& key);
    void moveAxis(const std::string& device, const std::string& axis, float value);
    void releaseAll();

    std::function<void(Target target, const std::string& code)> run;

private:
    void trigger(const Binding& binding, float value, int inputType);

    std::map<std::string, Binding> bindings_;
    std::map<std::string, Binding> pressed_;
};

}
