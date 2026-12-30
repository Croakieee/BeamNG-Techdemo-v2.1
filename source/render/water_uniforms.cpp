#include "render/water_uniforms.h"

#include <algorithm>
#include <cmath>

namespace beamng {

namespace {

constexpr float kWaveDistance = 50.0f;
constexpr int kLargestGrid = 64;

}

WaterUniforms waterUniforms(const WaterVolume& water, bool refracted, bool reflected)
{
    const auto cells = [&](float length) {
        return static_cast<float>(std::clamp(static_cast<int>(std::ceil(length / std::fmax(water.gridSize, 0.1f))), 1, kLargestGrid));
    };
    WaterUniforms result{};
    result.surface = simd_make_float4(water.position.x, water.position.y, water.position.z, water.rippleMagnitude);
    result.size = simd_make_float4(water.size.x, water.size.y, water.size.z, 0.0f);
    result.grid = simd_make_float4(cells(water.size.x), cells(water.size.y), kWaveDistance, 0.0f);
    for (std::size_t i = 0; i < water.waves.size(); ++i) {
        const WaterWave& wave = water.waves[i];
        const WaterRipple& ripple = water.ripples[i];
        const float angle = std::atan2(ripple.direction[0], -ripple.direction[1]);
        result.waves[i] = simd_make_float4(wave.direction[0], wave.direction[1], wave.speed, wave.magnitude);
        result.ripples[i] = simd_make_float4(ripple.direction[0], ripple.direction[1], ripple.scale[0], ripple.scale[1]);
        result.rippleMotions[i] = simd_make_float4(ripple.speed, std::cos(angle), std::sin(angle), ripple.magnitude);
    }
    for (std::size_t i = 0; i < water.foam.size(); ++i) {
        const WaterFoam& foam = water.foam[i];
        result.foamLayers[i] = simd_make_float4(foam.direction[0] * foam.speed, foam.direction[1] * foam.speed, foam.scale[0], foam.scale[1]);
    }
    result.foam = simd_make_float4(water.foamOpacity, std::fmax(water.foamDepth, 0.001f), water.foamAmbient, water.foamRipple);
    result.color = simd_make_float4(water.color.r, water.color.g, water.color.b, water.color.a);
    result.underwater = simd_make_float4(water.underwaterColor.r, water.underwaterColor.g, water.underwaterColor.b, water.underwaterColor.a);
    result.specular = simd_make_float4(water.specularColor.r, water.specularColor.g, water.specularColor.b, water.specularPower);
    result.fresnel = simd_make_float4(water.fresnelBias, water.fresnelPower, water.reflectivity, 0.0f);
    result.fog = simd_make_float4(water.fogDensity, water.fogOffset, std::fmax(water.wetDepth, 0.001f), water.wetDarkening);
    result.distortion = simd_make_float4(water.distortStart, std::fmax(water.distortEnd, 0.001f), std::fmax(water.distortDepth, 0.001f), 0.0f);
    result.options = simd_make_float4(refracted ? 1.0f : 0.0f, water.emissive ? 1.0f : 0.0f, reflected ? 1.0f : 0.0f, std::fmax(water.gradientDepth, 0.001f));
    return result;
}

}
