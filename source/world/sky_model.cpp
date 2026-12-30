#include "world/sky_model.h"

#include <algorithm>
#include <cmath>

namespace beamng {

namespace {

constexpr float kPi = 3.1415927f;
constexpr float kPlanetRadius = 6378000.0f;
constexpr float kDomeRadius = 200000.0f;
constexpr float kScale = 40.0f;
constexpr float kRayleighDepth = 0.25f;
constexpr float kMieScattering = 0.00062f;
constexpr float kMiePhase = -0.991f;
constexpr int kSamples = 2;
constexpr int kDomeSteps = 50;
constexpr float kDarkSine = -0.12f;
constexpr float kLowSunSine = 0.3f;
constexpr float kNightSkyBrightness = 0.006f;
constexpr float kLowSunGreen = 0.6f;
constexpr float kLowSunBlue = 0.3f;

float vernierScale(float cosine)
{
    const float x = 1.0f - cosine;
    return 0.25f * std::exp(-0.00287f + x * (0.459f + x * (3.83f + x * (-6.80f + x * 5.25f))));
}

Vector3 directionOf(float yaw, float pitch)
{
    return {std::cos(pitch) * std::sin(yaw), std::cos(pitch) * std::cos(yaw), std::sin(pitch)};
}

Vector3 multiply(const Vector3& a, const Vector3& b)
{
    return {a.x * b.x, a.y * b.y, a.z * b.z};
}

Vector3 exposed(const Vector3& color, float exposure)
{
    Vector3 result{1.0f - std::exp(-exposure * color.x), 1.0f - std::exp(-exposure * color.y), 1.0f - std::exp(-exposure * color.z)};
    const float largest = std::fmax(result.x, std::fmax(result.y, result.z));
    return largest > 1.0f ? result * (1.0f / largest) : result;
}

Vector3 colorAt(const SkyScattering& sky, const Vector3& sun, const Vector3& position, float exposure)
{
    const Vector3 camera{0.0f, 0.0f, 1.0f};
    const Vector3 target = position * (1.0f / kPlanetRadius) + camera;
    Vector3 ray = target - camera;
    const float distance = length(ray);
    ray = ray * (1.0f / distance);
    const float scaleOverDepth = kScale / kRayleighDepth;
    const float startOffset = vernierScale(ray.z);
    const float sampleLength = distance / static_cast<float>(kSamples);
    Vector3 point = camera + ray * (sampleLength * 0.5f);
    Vector3 front;
    const Vector3 absorbed = sky.inverseWavelengths * sky.rayleigh4Pi + Vector3{sky.mie4Pi, sky.mie4Pi, sky.mie4Pi};
    for (int i = 0; i < kSamples; ++i) {
        const float height = length(point);
        const float depth = std::exp(scaleOverDepth * (1.0f - height));
        const float scatter = startOffset + depth * (vernierScale(dot(sun, point) / height) - vernierScale(dot(ray, point) / height));
        const float weight = depth * sampleLength * kScale;
        front = front + Vector3{std::exp(-scatter * absorbed.x), std::exp(-scatter * absorbed.y), std::exp(-scatter * absorbed.z)} * weight;
        point = point + ray * sampleLength;
    }
    const float cosine = -dot(sun, ray);
    const float g = kMiePhase;
    const float phase = 1.5f * ((1.0f - g * g) / (2.0f + g * g)) * (1.0f + cosine * cosine) / std::pow(std::fabs(1.0f + g * g - 2.0f * g * cosine), 1.5f);
    const Vector3 color = multiply(front, sky.inverseWavelengths) * sky.rayleighBrightness + front * (phase * sky.mieBrightness);
    return exposed(color, exposure);
}

float mix(float a, float b, float amount)
{
    return a + (b - a) * amount;
}

float smoothStep(float low, float high, float value)
{
    const float x = std::clamp((value - low) / (high - low), 0.0f, 1.0f);
    return x * x * (3.0f - 2.0f * x);
}

Color4 mix(const Color4& a, const Color4& b, float amount)
{
    return {mix(a.r, b.r, amount), mix(a.g, b.g, amount), mix(a.b, b.b, amount), mix(a.a, b.a, amount)};
}

Vector3 toVector(const Color4& color)
{
    return {color.r, color.g, color.b};
}

}

SkyScattering scatteringOf(const SkyDescription& sky)
{
    SkyScattering result;
    const float mie = kMieScattering * sky.sunSize;
    result.rayleighBrightness = sky.rayleighScattering * sky.skyBrightness;
    result.rayleigh4Pi = sky.rayleighScattering * 4.0f * kPi;
    result.mieBrightness = mie * sky.skyBrightness;
    result.mie4Pi = mie * 4.0f * kPi;
    result.inverseWavelengths = {1.0f / std::pow(0.65f, 4.0f), 1.0f / std::pow(0.57f, 4.0f), 1.0f / std::pow(0.475f, 4.0f)};
    result.scale = kScale;
    return result;
}

SkyDescription skyAtItsHour(const SkyDescription& sky)
{
    const float height = std::sin(sky.elevation * kPi / 180.0f);
    if (height >= kLowSunSine)
        return sky;
    SkyDescription result = sky;
    const float day = smoothStep(kDarkSine, kLowSunSine, height);
    result.darkness = 1.0f - day;
    result.fogScale = mix(sky.nightFogColor, sky.fogScale, day);
    if (height <= kDarkSine) {
        result.azimuth = sky.moonAzimuth;
        result.elevation = sky.moonElevation;
        result.skyBrightness = sky.skyBrightness * kNightSkyBrightness;
        result.sunScale = sky.moonColor;
        result.brightness = 1.0f;
        return result;
    }
    result.sunScale.g *= mix(kLowSunGreen, 1.0f, day);
    result.sunScale.b *= mix(kLowSunBlue, 1.0f, day);
    result.brightness = sky.brightness * smoothStep(kDarkSine, kLowSunSine * 0.5f, height);
    return result;
}

SkyColors colorsOf(const SkyDescription& sky)
{
    SkyColors colors;
    const float yaw = sky.azimuth * kPi / 180.0f;
    colors.sunDirection = directionOf(yaw, sky.elevation * kPi / 180.0f);
    const SkyScattering scattering = scatteringOf(sky);

    SkyScattering withoutMie = scattering;
    withoutMie.mieBrightness = 0.0f;
    int count = 0;
    for (int row = 0; row <= kDomeSteps; ++row) {
        for (int column = 0; column < kDomeSteps; ++column) {
            const float pitch = static_cast<float>(row) / kDomeSteps * kPi * 0.5f;
            const float turn = static_cast<float>(column) / kDomeSteps * kPi * 2.0f;
            colors.ambient = colors.ambient + colorAt(withoutMie, colors.sunDirection, directionOf(turn, pitch) * kDomeRadius, sky.exposure);
            ++count;
        }
    }
    colors.ambient = multiply(colors.ambient * (1.0f / static_cast<float>(count)), toVector(sky.ambientScale)) + toVector(sky.nightColor) * sky.darkness;

    colors.sun = toVector(sky.sunScale) * sky.brightness;
    colors.fog = toVector(sky.fogScale);
    return colors;
}

}
