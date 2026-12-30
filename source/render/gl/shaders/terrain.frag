#include "frame.glsl"
#include "lighting.glsl"

layout(std140, binding = 2) uniform TerrainBlock { TerrainUniforms terrain; };
layout(binding = 1) uniform usampler2D layerIds;
layout(binding = 2) uniform sampler2D diffuseMaps[8];
layout(binding = 10) uniform sampler2D detailMaps[8];
layout(binding = 18) uniform sampler2D normalMaps[8];

in Ground {
    vec3 world;
    vec3 normal;
    vec2 cell;
} ground;

out vec4 result;

void main()
{
    vec2 base = ground.cell - 0.5;
    ivec2 corner = ivec2(floor(base));
    vec2 ratio = base - floor(base);
    float weights[BEAMNG_TERRAIN_LAYERS];
    for (int i = 0; i < BEAMNG_TERRAIN_LAYERS; ++i)
        weights[i] = 0.0;
    for (int i = 0; i < 4; ++i) {
        ivec2 offset = ivec2(i & 1, i >> 1);
        uint id = texelFetch(layerIds, clamp(corner + offset, ivec2(0), ivec2(terrain.size - 1)), 0).r;
        vec2 share = mix(1.0 - ratio, ratio, vec2(offset));
        weights[min(id, uint(BEAMNG_TERRAIN_LAYERS - 1))] += share.x * share.y;
    }
    vec3 color = vec3(0.0);
    vec3 bump = vec3(0.0);
    float range = length(ground.world - frame.eyeAndTime.xyz);
    vec2 worldDx = dFdx(ground.world.xy);
    vec2 worldDy = dFdy(ground.world.xy);
    for (int i = 0; i < terrain.layerCount; ++i) {
        if (weights[i] <= 0.0)
            continue;
        vec4 sizes = terrain.layers[i].sizes;
        vec4 strengths = terrain.layers[i].strengths;
        vec3 texel = textureGrad(diffuseMaps[i], ground.world.xy / sizes.x, worldDx / sizes.x, worldDy / sizes.x).rgb;
        vec2 detailUv = ground.world.xy / sizes.y;
        vec2 dx = worldDx / sizes.y;
        vec2 dy = worldDy / sizes.y;
        float fade = saturate(1.0 - range / max(sizes.z, 0.01));
        if (fade > 0.0 && strengths.y > 0.0)
            texel += (textureGrad(detailMaps[i], detailUv, dx, dy).rgb * 2.0 - 1.0) * strengths.x * fade;
        if (fade > 0.0 && strengths.z > 0.0 && (frame.options & FRAME_NORMAL_MAPS) != 0u) {
            vec2 slope = textureGrad(normalMaps[i], detailUv, dx, dy).rg * 2.0 - 1.0;
            bump += vec3(slope * fade, 0.0) * weights[i];
        }
        color += saturate(texel) * weights[i];
    }
    vec3 geometryNormal = normalize(ground.normal);
    vec3 normal = normalize(geometryNormal + bump);
    Lighting lighting = computeLighting(ground.world, normal, geometryNormal, 16.0, ambientVisibility(gl_FragCoord));
    result = vec4(toDisplay(applyFog(color * lighting.diffuse, ground.world)), 1.0);
}
