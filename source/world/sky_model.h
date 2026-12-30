#pragma once

#include "world/level.h"

namespace beamng {

struct SkyColors {
    Vector3 sunDirection;
    Vector3 sun;
    Vector3 ambient;
    Vector3 fog;
};

struct SkyScattering {
    float rayleighBrightness = 0.0f;
    float rayleigh4Pi = 0.0f;
    float mieBrightness = 0.0f;
    float mie4Pi = 0.0f;
    Vector3 inverseWavelengths;
    float scale = 40.0f;
};

SkyScattering scatteringOf(const SkyDescription& sky);
SkyDescription skyAtItsHour(const SkyDescription& sky);
SkyColors colorsOf(const SkyDescription& sky);

}
