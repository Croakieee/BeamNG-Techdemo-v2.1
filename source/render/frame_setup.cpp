#include "render/frame_setup.h"

#include "game/game.h"
#include "render/view_math.h"
#include "world/sky_model.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace beamng {

namespace {

constexpr float kNightReflectionLoss = 0.93f;
constexpr std::array<float, BEAMNG_CASCADES> kCascadeEnds{kFirstCascadeEnd, kSecondCascadeEnd, 170.0f, 600.0f};
constexpr float kShadowDepth = 800.0f;
constexpr float kDegrees = 3.1415927f / 180.0f;
constexpr float kReferenceAspect = 4.0f / 3.0f;

}

void FrameSetup::prepare(Game& game, const GraphicsSettings& settings, simd_float2 size, float shadowMapSize)
{
    const Level& level = *game.level();
    camera = game.camera();
    nearClip = level.nearClip;
    viewAspect = size.x / std::fmax(size.y, 1.0f);
    fieldOfView = 2.0f * std::atan(std::tan(camera.fov * kDegrees * 0.5f) / kReferenceAspect);
    const simd_float4x4 projection = perspective(fieldOfView, viewAspect, nearClip, level.visibleDistance);
    uniforms.viewProjection = simd_mul(projection, viewFrom(camera.rotation, camera.position));
    uniforms.inverseViewProjection = simd_inverse(uniforms.viewProjection);
    uniforms.eyeAndTime = toSimd4(camera.position, static_cast<float>(std::fmod(game.time(), 10000.0)));
    uniforms.cameraRight = toSimd4(camera.rotation.columnX, 0.0f);
    uniforms.cameraUp = toSimd4(camera.rotation.columnZ, 0.0f);
    uniforms.cameraForward = toSimd4(camera.rotation.columnY, 0.0f);
    uniforms.screen = simd_make_float4(1.0f / size.x, 1.0f / size.y, nearClip, level.visibleDistance);
    uniforms.options = (settings.highDynamicRange.enabled ? FRAME_HIGH_RANGE : 0u) | (settings.occlusion.enabled ? FRAME_OCCLUSION : 0u)
                     | (settings.specular ? FRAME_SPECULAR : 0u) | (settings.normalMaps ? FRAME_NORMAL_MAPS : 0u) | (settings.shadows ? FRAME_SHADOWS : 0u)
                     | (needsPrepass(settings) ? FRAME_PREPASS : 0u);
    uniforms.shadowTaps = settings.shadowFilter == ShadowFilter::None ? 1 : settings.shadowFilter == ShadowFilter::Soft ? 3 : 4;
    prepareSky(level, game.time());
    prepareLights(game);
    prepareShadows(shadowMapSize);
}

void FrameSetup::prepareSky(const Level& level, double time)
{
    const SkyDescription sky = skyAtItsHour(level.sky);
    const SkyColors colors = colorsOf(sky);
    const SkyScattering scattering = scatteringOf(sky);
    uniforms.sunDirection = toSimd4(colors.sunDirection, 0.0f);
    uniforms.sunColor = toSimd4(colors.sun, 1.0f);
    uniforms.ambientColor = toSimd4(colors.ambient, 1.0f - sky.darkness * kNightReflectionLoss);
    uniforms.fogColor = toSimd4(colors.fog, 1.0f);
    uniforms.fogParameters = simd_make_float4(level.fogDensity, level.fogDensityOffset,
                                              level.fogAtmosphereHeight > 0.0f ? 1.0f / level.fogAtmosphereHeight : 0.0f, 0.0f);
    uniforms.skyScattering = simd_make_float4(scattering.rayleighBrightness, scattering.rayleigh4Pi, scattering.mieBrightness, scattering.mie4Pi);
    uniforms.skyWavelengths = toSimd4(scattering.inverseWavelengths, scattering.scale);
    uniforms.skyColorize = simd_make_float4(sky.colorize.r, sky.colorize.g, sky.colorize.b, sky.colorizeAmount);

    const CloudDescription& clouds = level.clouds;
    std::array<simd_float2, 3> offsets;
    for (std::size_t i = 0; i < offsets.size(); ++i) {
        const double distance = time * static_cast<double>(clouds.windSpeed * clouds.textureSpeed[i]);
        offsets[i] = simd_make_float2(static_cast<float>(std::fmod(-static_cast<double>(clouds.textureDirection[i][0]) * distance, 1.0)),
                                      static_cast<float>(std::fmod(-static_cast<double>(clouds.textureDirection[i][1]) * distance, 1.0)));
    }
    uniforms.cloudOffsets01 = simd_make_float4(offsets[0], offsets[1]);
    uniforms.cloudOffset2AndScale0 = simd_make_float4(offsets[2], clouds.textureScale[0], 0.0f);
    uniforms.cloudScale12HeightCoverage = simd_make_float4(clouds.textureScale[1], clouds.textureScale[2], clouds.height, clouds.coverage);
    uniforms.cloudColorAndExposure = simd_make_float4(clouds.baseColor.r, clouds.baseColor.g, clouds.baseColor.b, clouds.exposure);
}

void FrameSetup::prepareLights(Game& game)
{
    uniforms.lightCount = 0;
    const auto add = [&](const LightUniforms& light) {
        if (uniforms.lightCount < BEAMNG_MAX_LIGHTS)
            uniforms.lights[uniforms.lightCount++] = light;
    };
    for (int slot = 0; slot < game.engine()->slotCount(); ++slot) {
        Vehicle* vehicle = game.engine()->vehicle(slot);
        for (int i = 0; i < vehicle->propCount(); ++i) {
            const SpotLight* light = vehicle->prop(i)->light();
            if (!light || !light->enabled || light->brightness <= 0.0f)
                continue;
            const simd_float4 color = toSimd4(light->color) * light->brightness;
            add({toSimd4(vehicle->drawnOrigin() + light->placement.position, light->range),
                 toSimd4(light->placement.rotation.columnY, std::cos(light->outerAngle * 0.5f * kDegrees)),
                 simd_make_float4(color.xyz, std::cos(light->innerAngle * 0.5f * kDegrees))});
        }
    }
    for (const LightSource& light : game.level()->lights) {
        if (length(light.position - camera.position) > light.radius + 250.0f)
            continue;
        const simd_float3 color = simd_make_float3(light.color.r, light.color.g, light.color.b) * light.brightness;
        add({toSimd4(light.position, light.radius),
             toSimd4(light.direction, light.spot ? std::cos(light.outerAngle * 0.5f * kDegrees) : -2.0f),
             simd_make_float4(color, std::cos(light.innerAngle * 0.5f * kDegrees))});
    }
}

void FrameSetup::prepareShadows(float mapSize)
{
    const Vector3 toSun{uniforms.sunDirection.x, uniforms.sunDirection.y, uniforms.sunDirection.z};
    const Matrix3 rotation = orientationFrom(toSun * -1.0f);
    const float tangent = std::tan(fieldOfView * 0.5f);
    const float spread = tangent * tangent * (1.0f + viewAspect * viewAspect);
    float start = nearClip;
    for (std::size_t i = 0; i < kCascadeEnds.size(); ++i) {
        const float end = kCascadeEnds[i];
        const float middle = std::fmin((start + end) * 0.5f * (1.0f + spread), end);
        const float radius = std::ceil(std::sqrt((end - middle) * (end - middle) + end * end * spread));
        const float texel = radius * 2.0f / mapSize;
        const Vector3 center = camera.position + camera.rotation.columnY * middle;
        Vector3 local = transpose(rotation) * center;
        local.x = std::floor(local.x / texel) * texel;
        local.z = std::floor(local.z / texel) * texel;
        const Vector3 eye = rotation * local + toSun * (kShadowDepth * 0.5f);
        uniforms.shadowMatrices[i] = simd_mul(orthographic(radius, 0.0f, kShadowDepth), viewFrom(rotation, eye));
        start = end;
    }
    uniforms.cascadeEnds = simd_make_float4(kCascadeEnds[0], kCascadeEnds[1], kCascadeEnds[2], kCascadeEnds[3]);
}

FrameUniforms FrameSetup::mirrored(float height, simd_float2 pixel) const
{
    simd_float4x4 mirror = matrix_identity_float4x4;
    mirror.columns[2].z = -1.0f;
    mirror.columns[3].z = 2.0f * height;
    const auto turn = [](simd_float4 direction) { return simd_make_float4(direction.x, direction.y, -direction.z, direction.w); };
    FrameUniforms result = uniforms;
    result.viewProjection = simd_mul(uniforms.viewProjection, mirror);
    result.inverseViewProjection = simd_inverse(result.viewProjection);
    result.eyeAndTime.z = 2.0f * height - uniforms.eyeAndTime.z;
    result.cameraRight = turn(uniforms.cameraRight);
    result.cameraUp = turn(uniforms.cameraUp);
    result.cameraForward = turn(uniforms.cameraForward);
    result.screen.xy = pixel;

    const simd_float4 plane = simd_mul(simd_inverse(simd_transpose(result.viewProjection)), simd_make_float4(0.0f, 0.0f, 1.0f, -height));
    const simd_float4 corner = simd_make_float4(plane.x < 0.0f ? -1.0f : 1.0f, plane.y < 0.0f ? -1.0f : 1.0f, 1.0f, 1.0f);
    const simd_float4 nearPlane = plane / simd_dot(plane, corner);
    simd_float4x4 rows = simd_transpose(result.viewProjection);
    rows.columns[2] = nearPlane.x * rows.columns[0] + nearPlane.y * rows.columns[1] + nearPlane.z * rows.columns[2] + nearPlane.w * rows.columns[3];
    result.viewProjection = simd_transpose(rows);
    return result;
}

PostView FrameSetup::postView(const Game& game, const GraphicsSettings& settings) const
{
    PostView result;
    const float vertical = 1.0f / std::tan(fieldOfView * 0.5f);
    result.projectionScale = simd_make_float2(vertical / viewAspect, vertical);
    result.farClip = uniforms.screen.w;
    result.focusDistance = settings.depthOfField.autoFocus ? game.focusDistance(result.farClip) : settings.depthOfField.focalDistance;
    const simd_float4 sun = simd_mul(uniforms.viewProjection, simd_make_float4(uniforms.eyeAndTime.xyz + uniforms.sunDirection.xyz * result.farClip * 0.5f, 1.0f));
    result.sunFacing = simd_dot(uniforms.sunDirection.xyz, uniforms.cameraForward.xyz);
    if (sun.w > 0.0f)
        result.sunPosition = simd_make_float2(sun.x / sun.w * 0.5f + 0.5f, 0.5f - sun.y / sun.w * 0.5f);
    result.frameTime = game.frameTime();
    return result;
}

}
