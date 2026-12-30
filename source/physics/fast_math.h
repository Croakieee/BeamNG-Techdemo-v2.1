#pragma once

#include <cstdint>
#include <cstring>

namespace beamng {

constexpr float kTiny = 1.0e-25f;
constexpr float kOneAsBits = 1065353216.0f;

inline float floatFromBits(std::int32_t bits)
{
    float value;
    std::memcpy(&value, &bits, sizeof(value));
    return value;
}

inline std::int32_t bitsFromFloat(float value)
{
    std::int32_t bits;
    std::memcpy(&bits, &value, sizeof(bits));
    return bits;
}

inline float fastExp(float x)
{
    constexpr float kLimit = 88.0f;
    constexpr float kScale = 11903210.0f;
    constexpr float kOverflow = 9.9999997e37f;

    if (x < -kLimit)
        return 0.0f;
    if (x > kLimit)
        return kOverflow;
    return floatFromBits(static_cast<std::int32_t>(x * kScale + kOneAsBits));
}

inline float fastPow(float base, float exponent)
{
    const float logarithm = static_cast<float>(bitsFromFloat(base) - bitsFromFloat(1.0f));
    return floatFromBits(static_cast<std::int32_t>(exponent * logarithm + kOneAsBits));
}

inline float minimum(float a, float b) { return b < a ? b : a; }
inline float maximum(float a, float b) { return a > b ? a : b; }

}
