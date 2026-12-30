#include "audio/sound_placement.h"

#include <algorithm>
#include <cmath>

namespace beamng {

namespace {

constexpr float kSlowestSpeed = 0.25f;
constexpr float kFastestSpeed = 4.0f;
constexpr float kNearestPanDistance = 3.0f;
constexpr float kPanStrength = 0.7f;

}

SoundPlacement placeSound(const SoundProfile& profile, const Vector3& position, float volume, const Listener& listener)
{
    SoundPlacement placement;
    placement.gain = std::clamp(volume * profile.volume, 0.0f, 1.0f);
    if (!profile.positional)
        return placement;
    const Vector3 offset = position - listener.position;
    const float distance = length(offset);
    const float range = std::fmax(profile.maximumDistance - profile.referenceDistance, 0.01f);
    placement.gain *= 1.0f - std::clamp((distance - profile.referenceDistance) / range, 0.0f, 1.0f);
    placement.pan = std::clamp(dot(offset, listener.right) / std::fmax(distance, kNearestPanDistance), -1.0f, 1.0f) * kPanStrength;
    return placement;
}

float playbackRate(float pitch)
{
    return pitch > 0.0f ? std::clamp(pitch, kSlowestSpeed, kFastestSpeed) : 1.0f;
}

}
