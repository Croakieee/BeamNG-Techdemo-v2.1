#include "render/effect_geometry.h"

#include "game/game.h"
#include "render/view_math.h"

#include <algorithm>
#include <cmath>

namespace beamng {

namespace {

constexpr float kMarkSize = 0.09f;

}

std::vector<ColoredVertex> markVertices(const Game& game)
{
    std::vector<ColoredVertex> vertices;
    for (const SkidMark& mark : game.skidMarks()) {
        const Matrix3 plane = orientationFrom(normalized(mark.normal));
        const Vector3 center = mark.position + mark.normal * 0.015f;
        const simd_float4 color = simd_make_float4(0.05f, 0.05f, 0.05f, std::clamp(mark.opacity, 0.0f, 1.0f) * 0.7f);
        const auto corner = [&](float x, float y) {
            vertices.push_back({toSimd4(center + (plane.columnX * x + plane.columnZ * y) * kMarkSize, 1.0f), color,
                                simd_make_float4(x * 0.5f + 0.5f, y * 0.5f + 0.5f, 0.0f, 0.0f)});
        };
        corner(-1.0f, -1.0f);
        corner(1.0f, -1.0f);
        corner(-1.0f, 1.0f);
        corner(-1.0f, 1.0f);
        corner(1.0f, -1.0f);
        corner(1.0f, 1.0f);
    }
    return vertices;
}

SpriteBatches spriteBatches(const Game& game, const FrameUniforms& uniforms)
{
    SpriteBatches batches;
    const float light = std::fmin(1.0f, (uniforms.ambientColor.y + uniforms.sunColor.y * 0.5f));
    for (const Particle& particle : game.particles().particles()) {
        const Color4 color = particle.color();
        const float shade = particle.emitter->additive ? 1.0f : light;
        batches[{particle.emitter->additive, particle.emitter->look.texture}].push_back(
            {toSimd4(particle.position, particle.size()), simd_make_float4(color.r * shade, color.g * shade, color.b * shade, color.a),
             simd_make_float4(std::cos(particle.spin), std::sin(particle.spin), particle.emitter->look.softness, 0.0f)});
    }
    for (auto& [look, sprites] : batches) {
        std::sort(sprites.begin(), sprites.end(), [&](const SpriteUniforms& a, const SpriteUniforms& b) {
            return simd_distance_squared(a.positionAndSize.xyz, uniforms.eyeAndTime.xyz) > simd_distance_squared(b.positionAndSize.xyz, uniforms.eyeAndTime.xyz);
        });
    }
    return batches;
}

std::vector<ColoredVertex> debugVertices(Vehicle& vehicle)
{
    std::vector<ColoredVertex> vertices;
    const auto line = [&](const Vector3& from, const Vector3& to, const Color& color) {
        vertices.push_back({toSimd4(from, 1.0f), toSimd4(color), {}});
        vertices.push_back({toSimd4(to, 1.0f), toSimd4(color), {}});
    };
    for (const DebugLine& source : vehicle.debugDrawer().lines())
        line(source.from, source.to, source.color);
    for (const DebugSphere& sphere : vehicle.debugDrawer().spheres()) {
        for (const Vector3& axis : {Vector3{1.0f, 0.0f, 0.0f}, Vector3{0.0f, 1.0f, 0.0f}, Vector3{0.0f, 0.0f, 1.0f}})
            line(sphere.center - axis * sphere.radius, sphere.center + axis * sphere.radius, sphere.color);
    }
    return vertices;
}

}
