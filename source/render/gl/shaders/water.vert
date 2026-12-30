#include "frame.glsl"

layout(std140, binding = 3) uniform WaterBlock { WaterUniforms water; };

out WaterPoint {
    vec3 world;
    vec3 slopeX;
    vec3 slopeY;
    float depth;
} result;

const vec2 kCorners[6] = vec2[6](vec2(0, 0), vec2(1, 0), vec2(0, 1), vec2(0, 1), vec2(1, 0), vec2(1, 1));

float waveHeight(vec2 point, float time)
{
    float height = 0.0;
    for (int i = 0; i < 3; ++i)
        height += water.waves[i].w * sin(time * water.waves[i].z + dot(point, water.waves[i].xy));
    return height;
}

void main()
{
    int cell = gl_VertexID / 6;
    ivec2 cells = ivec2(water.grid.xy);
    vec2 corner = (vec2(cell % cells.x, cell / cells.x) + kCorners[gl_VertexID % 6]) / vec2(cells) - 0.5;
    vec3 world = water.surface.xyz + vec3(corner * water.size.xy, 0.0);
    float time = frame.eyeAndTime.w;
    float range = length(world - frame.eyeAndTime.xyz);
    float fade = (1.0 - clamp(range, 1.0, water.grid.z) / water.grid.z) * saturate((range - 0.5) / 10.0);
    result.slopeX = vec3(1.0, 0.0, 0.0);
    result.slopeY = vec3(0.0, 1.0, 0.0);
    for (int i = 0; i < 3; ++i) {
        vec4 wave = water.waves[i];
        float slope = fade * wave.w * cos(dot(wave.xy, world.xy) + time * wave.z);
        result.slopeX.z += slope * wave.x;
        result.slopeY.z += slope * wave.y;
    }
    world.z += waveHeight(world.xy, time) * fade;
    result.world = world;
    gl_Position = frame.viewProjection * vec4(world, 1.0);
    result.depth = gl_Position.w;
}
