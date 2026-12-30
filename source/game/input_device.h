#pragma once

#include <string>
#include <vector>

namespace beamng {

struct InputDevice {
    std::string name;
    std::string productName;
    int vendor = 0;
    int product = 0;
    std::vector<std::string> axes;
    int buttonCount = 0;
    bool hasPointOfView = false;

    std::string vendorAndProduct() const;
    std::string guid() const;
    std::string features() const;
    std::string describe() const;
};

std::string describe(const std::vector<InputDevice>& devices);

}
