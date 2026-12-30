#include "frame.glsl"

layout(std140, binding = 2) uniform TerrainBlock { TerrainUniforms terrain; };
layout(binding = 0) uniform usampler2D heights;

layout(location = 0) in uvec2 gridCell;

out Ground {
    vec3 world;
    vec3 normal;
    vec2 cell;
} result;

float heightAt(ivec2 cell)
{
    return float(texelFetch(heights, clamp(cell, ivec2(0), ivec2(terrain.size - 1)), 0).r) / 32.0;
}

void main()
{
    ivec2 cell = ivec2(gridCell);
    float square = terrain.originAndSquare.w;
    float slopeX = heightAt(cell + ivec2(1, 0)) - heightAt(cell - ivec2(1, 0));
    float slopeY = heightAt(cell + ivec2(0, 1)) - heightAt(cell - ivec2(0, 1));
    result.world = vec3(terrain.originAndSquare.xy + vec2(cell) * square, terrain.originAndSquare.z + heightAt(cell));
    result.normal = normalize(vec3(-slopeX, -slopeY, 2.0 * square));
    result.cell = vec2(cell);
    gl_Position = frame.viewProjection * vec4(result.world, 1.0);
}
