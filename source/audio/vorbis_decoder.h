#pragma once

#include "audio/sound_data.h"

#include <optional>
#include <string>

namespace beamng {

std::optional<SoundData> decodeVorbis(const std::string& file);

}
