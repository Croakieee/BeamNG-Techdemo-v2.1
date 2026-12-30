#include "render/effect_uniforms.h"

#include <algorithm>
#include <array>

namespace beamng {

namespace {

constexpr std::array<int, 3> kNearSamples{4, 6, 8};
constexpr std::array<int, 3> kTotalSamples{12, 24, 32};
constexpr std::array<float, 3> kFocusSteps{0.2f, 0.3f, 0.5f};

}

bool needsPrepass(const GraphicsSettings& settings)
{
    return settings.occlusion.enabled || settings.depthOfField.enabled || settings.lightRays.enabled;
}

OcclusionUniforms occlusionUniforms(const OcclusionSettings& settings, const PostView& view)
{
    const auto quality = static_cast<std::size_t>(settings.quality);
    const auto ring = [](const OcclusionRing& source) {
        return simd_make_float4(source.radius, source.strength, source.minimumDepth, source.maximumDepth);
    };
    return {simd_make_float4(view.projectionScale.x * 0.5f, view.projectionScale.y * 0.5f, view.farClip, settings.strength), ring(settings.near), ring(settings.far),
                                     simd_make_float4(static_cast<float>(kNearSamples[quality]), static_cast<float>(kTotalSamples[quality]), 0.0f, 0.0f)};
}

FocusUniforms focusUniforms(const DepthOfFieldSettings& settings, const PostView& view)
{
    const float focus = view.focusDistance / view.farClip;
    const float range = (settings.minimumRange + (settings.maximumRange - settings.minimumRange) * focus) / view.farClip * 0.5f;
    const float nearEnd = std::max(focus - range, 0.0f);
    const float farStart = std::min(focus + range, 1.0f);
    FocusUniforms uniforms{};
    uniforms.nearEquation = simd_make_float4(settings.nearSlope, -settings.nearSlope * nearEnd, settings.nearBlur, 0.0f);
    uniforms.farEquation = simd_make_float4(settings.farSlope, -settings.farSlope * farStart, settings.farBlur, 0.0f);
    uniforms.lerpScale = simd_make_float4(-1.0f / kFocusSteps[0], -1.0f / kFocusSteps[1], -1.0f / kFocusSteps[2], 1.0f / kFocusSteps[2]);
    uniforms.lerpBias = simd_make_float4(1.0f, (1.0f - kFocusSteps[2]) / kFocusSteps[1], 1.0f / kFocusSteps[2], (kFocusSteps[2] - 1.0f) / kFocusSteps[2]);
    return uniforms;
}

RangeUniforms rangeUniforms(const GraphicsSettings& settings, const PostView& view)
{
    const HighDynamicRangeSettings& high = settings.highDynamicRange;
    RangeUniforms range{};
    range.tone = simd_make_float4(high.toneMapping, high.middleGray, high.minimumLuminance, high.adaptRate * view.frameTime);
    range.bloom = simd_make_float4(high.brightPassThreshold, high.blurMultiplier, high.blurMean, high.blurDeviation);
    range.shift = simd_make_float4(high.blueShiftColor[0], high.blueShiftColor[1], high.blueShiftColor[2], high.blueShift);
    range.output = simd_make_float4(high.bloom, 1.0f / settings.gamma, 0.0f, 0.0f);
    return range;
}

RayUniforms rayUniforms(const LightRaySettings& light, const PostView& view)
{
    RayUniforms rays{};
    rays.sunAndAmount = simd_make_float4(view.sunPosition.x, view.sunPosition.y, std::clamp(view.sunFacing, 0.0f, 1.0f), light.brightness);
    rays.march = simd_make_float4(light.sampleCount, light.density, light.weight, light.decay);
    rays.exposure = simd_make_float4(light.exposure, 0.0f, 0.0f, 0.0f);
    return rays;
}

}
