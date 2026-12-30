#include "game/input_device.h"

#include <cstdio>

namespace beamng {

namespace {

constexpr const char* kPointsOfView[] = {"lpov", "rpov", "upov", "dpov"};

std::string hexadecimal(int value)
{
    char text[16];
    std::snprintf(text, sizeof text, "%04X", static_cast<unsigned>(value) & 0xFFFFu);
    return text;
}

std::string plainText(const std::string& text)
{
    std::string result;
    for (const char c : text) {
        if (c != '"' && c != '\\' && c != '\'' && static_cast<unsigned char>(c) >= ' ')
            result += c;
    }
    return result;
}

std::string named(const std::vector<std::string>& names)
{
    std::string result;
    for (const std::string& name : names)
        result += (result.empty() ? "{\"name\":\"" : ",{\"name\":\"") + name + "\"}";
    return "[" + result + "]";
}

}

std::string InputDevice::vendorAndProduct() const
{
    return hexadecimal(product) + " " + hexadecimal(vendor);
}

std::string InputDevice::guid() const
{
    return "{" + hexadecimal(product) + hexadecimal(vendor) + "-0000-0000-0000-504944564944}";
}

std::string InputDevice::features() const
{
    std::string result = "axes: " + std::to_string(axes.size());
    for (const std::string& axis : axes)
        result += "^" + axis;
    return result + ", buttons: " + std::to_string(buttonCount) + (hasPointOfView ? ", pov" : "");
}

std::string InputDevice::describe() const
{
    std::vector<std::string> buttons;
    for (int i = 0; i < buttonCount; ++i)
        buttons.push_back("button" + std::to_string(i));
    if (hasPointOfView)
        buttons.insert(buttons.end(), std::begin(kPointsOfView), std::end(kPointsOfView));
    return "{\"name\":\"" + name + "\",\"productName\":\"" + plainText(productName) + "\",\"vidpid\":\"" + hexadecimal(product) + hexadecimal(vendor)
         + "\",\"axes\":" + named(axes) + ",\"buttons\":" + named(buttons) + "}";
}

std::string describe(const std::vector<InputDevice>& devices)
{
    std::string result;
    for (const InputDevice& device : devices)
        result += (result.empty() ? "" : ",") + device.describe();
    return "{\"direct_input\":[" + result + "]}";
}

}
