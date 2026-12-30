#pragma once

#include "game/graphics_settings.h"
#include "render/effect_uniforms.h"
#include "render/shader_types.h"
#include "vehicle/vehicle_camera.h"
#include "world/level.h"

namespace beamng {

class Game;

constexpr float kShadowMapSize = 2048.0f;
constexpr float kFirstCascadeEnd = 14.0f;
constexpr float kSecondCascadeEnd = 50.0f;

class FrameSetup {
public:
    void prepare(Game& game, const GraphicsSettings& settings, simd_float2 size, float shadowMapSize);
    FrameUniforms mirrored(float height, simd_float2 pixel) const;
    PostView postView(const Game& game, const GraphicsSettings& settings) const;

    FrameUniforms uniforms{};
    CameraView camera;
    float nearClip = 0.1f;
    float fieldOfView = 1.0f;
    float viewAspect = 1.0f;

private:
    void prepareSky(const Level& level, double time);
    void prepareLights(Game& game);
    void prepareShadows(float mapSize);
};

}
