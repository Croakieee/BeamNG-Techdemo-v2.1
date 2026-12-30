#pragma once

#include "game/audio_output.h"

namespace beamng {

struct SoundPlacement {
    float gain = 0.0f;
    float pan = 0.0f;
};

SoundPlacement placeSound(const SoundProfile& profile, const Vector3& position, float volume, const Listener& listener);
float playbackRate(float pitch);

}
