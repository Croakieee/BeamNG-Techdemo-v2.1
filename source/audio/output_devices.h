#pragma once

#include <CoreAudio/CoreAudio.h>

#include <string>
#include <vector>

namespace beamng {

struct OutputDevice {
    AudioDeviceID id = kAudioObjectUnknown;
    std::string name;
};

std::vector<OutputDevice> listOutputDevices();
AudioDeviceID defaultOutputDevice();

}
