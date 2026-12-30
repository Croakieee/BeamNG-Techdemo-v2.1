#include "desktop/axis_names.h"

#include <algorithm>
#include <array>
#include <set>

#ifdef _WIN32
#include <windows.h>

#include <hidsdi.h>
#else
#include <filesystem>
#include <fstream>
#endif

namespace beamng {

namespace {

constexpr std::array<const char*, 8> kNames{"xaxis", "yaxis", "zaxis", "rxaxis", "ryaxis", "rzaxis", "slider", "slider1"};

#ifdef _WIN32

constexpr USHORT kGenericDesktop = 0x01;
constexpr USHORT kFirstAxis = 0x30;
constexpr USHORT kLastAxis = 0x37;

std::set<std::size_t> presentAxes(const std::string& devicePath)
{
    std::set<std::size_t> axes;
    const HANDLE device = CreateFileA(devicePath.c_str(), 0, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
    if (device == INVALID_HANDLE_VALUE)
        return axes;
    PHIDP_PREPARSED_DATA data = nullptr;
    HIDP_CAPS capabilities{};
    if (HidD_GetPreparsedData(device, &data) && HidP_GetCaps(data, &capabilities) == HIDP_STATUS_SUCCESS) {
        USHORT count = capabilities.NumberInputValueCaps;
        std::vector<HIDP_VALUE_CAPS> values(count);
        if (count > 0 && HidP_GetValueCaps(HidP_Input, values.data(), &count, data) == HIDP_STATUS_SUCCESS) {
            values.resize(count);
            for (const HIDP_VALUE_CAPS& value : values) {
                const USHORT first = value.IsRange ? value.Range.UsageMin : value.NotRange.Usage;
                const USHORT last = value.IsRange ? value.Range.UsageMax : value.NotRange.Usage;
                for (USHORT usage = std::max(first, kFirstAxis); value.UsagePage == kGenericDesktop && usage <= std::min(last, kLastAxis); ++usage)
                    axes.insert(static_cast<std::size_t>(usage - kFirstAxis));
            }
        }
    }
    if (data)
        HidD_FreePreparsedData(data);
    CloseHandle(device);
    return axes;
}

#else

std::set<std::size_t> presentAxes(const std::string& devicePath)
{
    const std::string name = std::filesystem::path(devicePath).filename().string();
    std::ifstream file("/sys/class/input/" + name + "/device/capabilities/abs");
    std::string word;
    std::string lowest;
    while (file >> word)
        lowest = word;
    const unsigned long long bits = lowest.empty() ? 0 : std::stoull(lowest, nullptr, 16);
    std::set<std::size_t> axes;
    for (std::size_t i = 0; i < kNames.size(); ++i) {
        if ((bits >> i & 1u) != 0)
            axes.insert(i);
    }
    return axes;
}

#endif

}

std::vector<std::string> axisNames(const std::string& devicePath, int axisCount)
{
    const std::size_t count = std::min(static_cast<std::size_t>(std::max(axisCount, 0)), kNames.size());
    std::vector<std::string> names;
    for (const std::size_t axis : presentAxes(devicePath)) {
        if (names.size() < count)
            names.push_back(kNames[axis]);
    }
    for (std::size_t i = 0; i < kNames.size() && names.size() < count; ++i) {
        if (std::find(names.begin(), names.end(), kNames[i]) == names.end())
            names.push_back(kNames[i]);
    }
    return names;
}

}
