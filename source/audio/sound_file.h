#pragma once

#include "audio/sound_data.h"

#include <memory>
#include <string>

namespace beamng {

std::shared_ptr<const SoundData> loadSound(const std::string& path);

}
