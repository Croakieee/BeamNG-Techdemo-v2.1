#pragma once

#include <cstddef>
#include <vector>

namespace beamng {

struct SoundData {
    int channels = 0;
    int sampleRate = 0;
    std::vector<float> samples;

    std::size_t frames() const { return channels > 0 ? samples.size() / static_cast<std::size_t>(channels) : 0; }
};

}
