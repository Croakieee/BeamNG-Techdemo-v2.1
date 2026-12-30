#pragma once

#include "render/shader_types.h"
#include "world/level.h"

namespace beamng {

WaterUniforms waterUniforms(const WaterVolume& water, bool refracted, bool reflected);

}
