#include "game/graphics_settings.h"

#include <algorithm>
#include <cmath>

namespace beamng {

namespace {

constexpr float kLargestGamma = 2.2f;
constexpr float kSmallestGamma = 0.001f;

class Reader {
public:
    explicit Reader(const torque::Interpreter& scripts) : scripts_(scripts) {}

    std::string text(const std::string& name) const { return scripts_.global(name); }
    float number(const std::string& name, float fallback) const
    {
        const std::string value = text(name);
        return value.empty() ? fallback : static_cast<float>(torque::toNumber(value));
    }
    bool flag(const std::string& name, bool fallback) const
    {
        const std::string value = text(name);
        return value.empty() ? fallback : torque::toBool(value);
    }
    torque::ObjectPointer effect(const std::string& name) const { return scripts_.findObject(name); }
    bool enabled(const std::string& name) const
    {
        const torque::ObjectPointer object = effect(name);
        return object && object->flag("isEnabled", false);
    }

private:
    const torque::Interpreter& scripts_;
};

OcclusionRing readRing(const Reader& reader, const std::string& prefix)
{
    OcclusionRing ring;
    ring.radius = reader.number(prefix + "Radius", ring.radius);
    ring.strength = reader.number(prefix + "Strength", ring.strength);
    ring.minimumDepth = reader.number(prefix + "DepthMin", ring.minimumDepth);
    ring.maximumDepth = reader.number(prefix + "DepthMax", ring.maximumDepth);
    return ring;
}

OcclusionSettings readOcclusion(const Reader& reader)
{
    OcclusionSettings settings;
    settings.enabled = reader.enabled("SSAOPostFx") && !torque::sameText(reader.text("$pref::lightManager"), "Basic Lighting");
    settings.quality = std::clamp(static_cast<int>(std::lround(reader.number("$SSAOPostFx::quality", 0.0f))), 0, 2);
    settings.strength = reader.number("$SSAOPostFx::overallStrength", settings.strength);
    settings.near = readRing(reader, "$SSAOPostFx::s");
    settings.far = readRing(reader, "$SSAOPostFx::l");
    settings.blurDepthTolerance = reader.number("$SSAOPostFx::blurDepthTol", settings.blurDepthTolerance);
    settings.blurNormalTolerance = reader.number("$SSAOPostFx::blurNormalTol", settings.blurNormalTolerance);
    return settings;
}

HighDynamicRangeSettings readHighDynamicRange(const Reader& reader)
{
    HighDynamicRangeSettings settings;
    settings.enabled = reader.enabled("HDRPostFX");
    settings.toneMapping = reader.number("$HDRPostFX::enableToneMapping", settings.toneMapping);
    settings.middleGray = reader.number("$HDRPostFX::keyValue", settings.middleGray);
    settings.minimumLuminance = std::max(reader.number("$HDRPostFX::minLuminace", settings.minimumLuminance), 0.00001f);
    settings.adaptRate = reader.number("$HDRPostFX::adaptRate", settings.adaptRate);
    settings.blueShift = reader.number("$HDRPostFX::enableBlueShift", settings.blueShift);
    const std::vector<float> color = torque::toFloats(reader.text("$HDRPostFX::blueShiftColor"));
    if (color.size() >= 3)
        settings.blueShiftColor = {color[0], color[1], color[2]};
    settings.bloom = reader.number("$HDRPostFX::enableBloom", settings.bloom);
    settings.brightPassThreshold = reader.number("$HDRPostFX::brightPassThreshold", settings.brightPassThreshold);
    settings.blurMultiplier = reader.number("$HDRPostFX::gaussMultiplier", settings.blurMultiplier);
    settings.blurMean = reader.number("$HDRPostFX::gaussMean", settings.blurMean);
    settings.blurDeviation = std::max(reader.number("$HDRPostFX::gaussStdDev", settings.blurDeviation), 0.001f);
    return settings;
}

LightRaySettings readLightRays(const Reader& reader)
{
    LightRaySettings settings;
    settings.enabled = reader.enabled("LightRayPostFX");
    settings.brightness = reader.number("$LightRayPostFX::brightScalar", settings.brightness);
    settings.sampleCount = reader.number("$LightRayPostFX::numSamples", settings.sampleCount);
    settings.density = reader.number("$LightRayPostFX::density", settings.density);
    settings.weight = reader.number("$LightRayPostFX::weight", settings.weight);
    settings.decay = reader.number("$LightRayPostFX::decay", settings.decay);
    settings.exposure = reader.number("$LightRayPostFX::exposure", settings.exposure);
    return settings;
}

DepthOfFieldSettings readDepthOfField(const Reader& reader)
{
    DepthOfFieldSettings settings;
    const torque::ObjectPointer effect = reader.effect("DOFPostEffect");
    if (!effect)
        return settings;
    settings.enabled = effect->flag("isEnabled", false);
    settings.autoFocus = effect->flag("autoFocusEnabled", false);
    settings.focalDistance = effect->number("focalDist", 0.0f);
    settings.nearBlur = effect->number("nearBlurMax", 0.0f);
    settings.farBlur = effect->number("farBlurMax", 0.0f);
    settings.minimumRange = effect->number("minRange", 0.0f);
    settings.maximumRange = effect->number("maxRange", 0.0f);
    settings.nearSlope = effect->number("nearSlope", 0.0f);
    settings.farSlope = effect->number("farSlope", 0.0f);
    return settings;
}

}

GraphicsSettings readGraphicsSettings(const torque::Interpreter& scripts)
{
    const Reader reader(scripts);
    GraphicsSettings settings;
    settings.meshDetail = reader.number("$pref::TS::detailAdjust", 1.0f);
    settings.grassDensity = std::clamp(reader.number("$pref::GroundCover::densityScale", 1.0f), 0.0f, 1.0f);
    settings.decals = reader.flag("$pref::decalMgr::enabled", true);
    settings.textureReduction = std::clamp(static_cast<int>(reader.number("$pref::Video::textureReductionLevel", 0.0f)), 0, 4);
    settings.terrainDetail = reader.number("$pref::Terrain::detailScale", 1.0f);
    settings.reflectionScale = reader.number("$pref::Reflect::refractTexScale", 1.0f);
    settings.shadowScale = std::clamp(reader.number("$pref::Shadows::textureScalar", 1.0f), 0.25f, 2.0f);
    settings.shadows = !reader.flag("$pref::Shadows::disable", false);
    const std::string filter = reader.text("$pref::Shadows::filterMode");
    settings.shadowFilter = torque::sameText(filter, "None") ? ShadowFilter::None
                          : torque::sameText(filter, "SoftShadowHighQuality") ? ShadowFilter::SoftHighQuality : ShadowFilter::Soft;
    settings.specular = !reader.flag("$pref::Video::disablePixSpecular", false);
    settings.normalMaps = !reader.flag("$pref::Video::disableNormalmapping", false);
    settings.waterReflections = !reader.flag("$pref::Water::disableTrueReflections", false);
    const std::vector<std::string> mode = torque::splitWords(reader.text("$pref::Video::mode"));
    const int samples = mode.size() > 5 ? static_cast<int>(torque::toNumber(mode[5])) : 4;
    settings.samples = samples >= 4 ? 4 : samples >= 2 ? 2 : 1;
    settings.gamma = std::clamp(reader.number("$pref::Video::Gamma", 1.0f), kSmallestGamma, kLargestGamma);
    settings.colorRamp = reader.text("$HDRPostFX::colorCorrectionRamp");
    settings.occlusion = readOcclusion(reader);
    settings.highDynamicRange = readHighDynamicRange(reader);
    settings.lightRays = readLightRays(reader);
    settings.depthOfField = readDepthOfField(reader);
    return settings;
}

}
