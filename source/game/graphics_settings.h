#pragma once

#include "torque/interpreter.h"

#include <array>
#include <string>

namespace beamng {

enum class ShadowFilter { None, Soft, SoftHighQuality };

struct OcclusionRing {
    float radius = 0.1f;
    float strength = 6.0f;
    float minimumDepth = 0.1f;
    float maximumDepth = 1.0f;
};

struct OcclusionSettings {
    bool enabled = false;
    int quality = 0;
    float strength = 2.0f;
    OcclusionRing near;
    OcclusionRing far;
    float blurDepthTolerance = 0.001f;
    float blurNormalTolerance = 0.95f;
};

struct HighDynamicRangeSettings {
    bool enabled = false;
    float toneMapping = 1.0f;
    float middleGray = 0.18f;
    float minimumLuminance = 0.001f;
    float adaptRate = 2.0f;
    float blueShift = 0.0f;
    std::array<float, 3> blueShiftColor{1.05f, 0.97f, 1.27f};
    float bloom = 1.0f;
    float brightPassThreshold = 1.0f;
    float blurMultiplier = 0.3f;
    float blurMean = 0.0f;
    float blurDeviation = 0.8f;
};

struct LightRaySettings {
    bool enabled = false;
    float brightness = 0.75f;
    float sampleCount = 40.0f;
    float density = 0.94f;
    float weight = 5.65f;
    float decay = 1.0f;
    float exposure = 0.0005f;
};

struct DepthOfFieldSettings {
    bool enabled = false;
    bool autoFocus = false;
    float focalDistance = 0.0f;
    float nearBlur = 0.0f;
    float farBlur = 0.0f;
    float minimumRange = 0.0f;
    float maximumRange = 0.0f;
    float nearSlope = 0.0f;
    float farSlope = 0.0f;
};

struct GraphicsSettings {
    float meshDetail = 1.0f;
    float grassDensity = 1.0f;
    bool decals = true;
    int textureReduction = 0;
    float terrainDetail = 1.0f;
    float reflectionScale = 1.0f;
    float shadowScale = 1.0f;
    ShadowFilter shadowFilter = ShadowFilter::Soft;
    bool shadows = true;
    bool specular = true;
    bool normalMaps = true;
    bool waterReflections = true;
    int samples = 4;
    float gamma = 1.0f;
    std::string colorRamp;
    int textureVersion = 0;
    OcclusionSettings occlusion;
    HighDynamicRangeSettings highDynamicRange;
    LightRaySettings lightRays;
    DepthOfFieldSettings depthOfField;
};

GraphicsSettings readGraphicsSettings(const torque::Interpreter& scripts);

}
