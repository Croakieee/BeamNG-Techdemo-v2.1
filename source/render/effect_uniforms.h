#pragma once

#include "game/graphics_settings.h"
#include "render/shader_types.h"

namespace beamng {

struct PostView {
    simd_float2 projectionScale;
    float farClip = 1000.0f;
    float focusDistance = 0.0f;
    simd_float2 sunPosition;
    float sunFacing = 0.0f;
    float frameTime = 0.0f;
};

bool needsPrepass(const GraphicsSettings& settings);
OcclusionUniforms occlusionUniforms(const OcclusionSettings& settings, const PostView& view);
FocusUniforms focusUniforms(const DepthOfFieldSettings& settings, const PostView& view);
RangeUniforms rangeUniforms(const GraphicsSettings& settings, const PostView& view);
RayUniforms rayUniforms(const LightRaySettings& light, const PostView& view);

}
