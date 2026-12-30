#include "audio/output_devices.h"

#import <Foundation/Foundation.h>

namespace beamng {

namespace {

AudioObjectPropertyAddress propertyAddress(AudioObjectPropertySelector selector, AudioObjectPropertyScope scope = kAudioObjectPropertyScopeGlobal)
{
    return {selector, scope, kAudioObjectPropertyElementMain};
}

bool hasOutput(AudioDeviceID device)
{
    const AudioObjectPropertyAddress address = propertyAddress(kAudioDevicePropertyStreams, kAudioDevicePropertyScopeOutput);
    UInt32 size = 0;
    return AudioObjectGetPropertyDataSize(device, &address, 0, nullptr, &size) == noErr && size > 0;
}

std::string deviceName(AudioDeviceID device)
{
    const AudioObjectPropertyAddress address = propertyAddress(kAudioObjectPropertyName);
    CFStringRef name = nullptr;
    UInt32 size = sizeof name;
    if (AudioObjectGetPropertyData(device, &address, 0, nullptr, &size, &name) != noErr || !name)
        return {};
    NSString* text = CFBridgingRelease(name);
    return text.UTF8String;
}

}

std::vector<OutputDevice> listOutputDevices()
{
    const AudioObjectPropertyAddress address = propertyAddress(kAudioHardwarePropertyDevices);
    UInt32 size = 0;
    if (AudioObjectGetPropertyDataSize(kAudioObjectSystemObject, &address, 0, nullptr, &size) != noErr)
        return {};
    std::vector<AudioDeviceID> ids(size / sizeof(AudioDeviceID));
    if (AudioObjectGetPropertyData(kAudioObjectSystemObject, &address, 0, nullptr, &size, ids.data()) != noErr)
        return {};
    std::vector<OutputDevice> devices;
    for (const AudioDeviceID id : ids) {
        if (!hasOutput(id))
            continue;
        if (std::string name = deviceName(id); !name.empty())
            devices.push_back({id, std::move(name)});
    }
    return devices;
}

AudioDeviceID defaultOutputDevice()
{
    const AudioObjectPropertyAddress address = propertyAddress(kAudioHardwarePropertyDefaultOutputDevice);
    AudioDeviceID device = kAudioObjectUnknown;
    UInt32 size = sizeof device;
    AudioObjectGetPropertyData(kAudioObjectSystemObject, &address, 0, nullptr, &size, &device);
    return device;
}

}
