#include <metal_stdlib>
#include "shader_types.h"

using namespace metal;

constexpr sampler surfaceSampler(filter::linear, mip_filter::linear, address::repeat, max_anisotropy(8));
constexpr sampler clampSampler(filter::linear, mip_filter::linear, address::clamp_to_edge);
constexpr sampler shadowSampler(filter::linear, address::clamp_to_edge, compare_func::less_equal);

struct MeshVertex {
    packed_float3 position;
    packed_float3 normal;
    packed_float3 tangent;
    float handedness;
    packed_float2 uv;
    packed_float2 uv2;
    uchar4 color;
};

struct SurfaceInput {
    float4 position [[position]];
    float3 world;
    float3 normal;
    float3 tangent;
    float3 bitangent;
    float2 uv;
    float4 color;
};

constant float kGlowStrength = 3.0;
constant bool kCutout [[function_constant(0)]];

float luminance(float3 color)
{
    return dot(color, float3(0.30, 0.59, 0.11));
}

float3 toDisplay(float3 color, constant FrameUniforms& frame)
{
    return (frame.options & FRAME_HIGH_RANGE) != 0 ? clamp(color, 0.0, FRAME_BRIGHTEST) : saturate(color);
}

float ambientVisibility(float4 position, constant FrameUniforms& frame, texture2d<float> occlusion)
{
    return (frame.options & FRAME_OCCLUSION) != 0 ? 1.0 - occlusion.sample(clampSampler, position.xy * frame.screen.xy).r : 1.0;
}

float3 applyFog(float3 color, float3 world, constant FrameUniforms& frame)
{
    float distance = length(world - frame.eyeAndTime.xyz) - frame.fogParameters.y;
    float height = saturate(1.0 - world.z * frame.fogParameters.z);
    float clear = exp(-frame.fogParameters.x * max(distance, 0.0) * height);
    return mix(frame.fogColor.rgb, color, saturate(clear));
}

float sunVisibility(float3 world, float3 normal, constant FrameUniforms& frame, depth2d_array<float> shadows)
{
    float depth = dot(world - frame.eyeAndTime.xyz, frame.cameraForward.xyz);
    if ((frame.options & FRAME_SHADOWS) == 0)
        return 1.0;
    int cascade = int(dot(float4(depth > frame.cascadeEnds), float4(1.0)));
    if (cascade >= BEAMNG_CASCADES)
        return 1.0;
    float texel = frame.cascadeEnds[cascade] * 0.0015;
    float3 position = (frame.shadowMatrices[cascade] * float4(world + normal * texel, 1.0)).xyz;
    float2 uv = position.xy * float2(0.5, -0.5) + 0.5;
    float size = 1.0 / float(shadows.get_width());
    float lit = 0.0;
    int taps = frame.shadowTaps;
    float middle = float(taps - 1) * 0.5;
    for (int y = 0; y < taps; ++y)
        for (int x = 0; x < taps; ++x)
            lit += shadows.sample_compare(shadowSampler, uv + (float2(x, y) - middle) * size, cascade, position.z - 0.0002);
    float visible = lit / float(taps * taps);
    float fade = cascade == BEAMNG_CASCADES - 1 ? smoothstep(0.8, 1.0, depth / frame.cascadeEnds.w) : 0.0;
    return mix(visible, 1.0, fade);
}

struct Lighting {
    float3 diffuse;
    float3 specular;
};

Lighting computeLighting(float3 world, float3 normal, float3 geometryNormal, float power, float ambient, constant FrameUniforms& frame, depth2d_array<float> shadows)
{
    float3 view = normalize(frame.eyeAndTime.xyz - world);
    Lighting result;
    float incidence = saturate(dot(normal, frame.sunDirection.xyz)) * smoothstep(-0.05, 0.1, dot(geometryNormal, frame.sunDirection.xyz));
    float visible = incidence > 0.0 ? sunVisibility(world, geometryNormal, frame, shadows) : 0.0;
    float3 sun = frame.sunColor.rgb * incidence * visible;
    float3 halfway = normalize(view + frame.sunDirection.xyz);
    result.diffuse = frame.ambientColor.rgb * (0.85 + 0.15 * normal.z) * ambient + sun;
    result.specular = sun * pow(saturate(dot(normal, halfway)), power);
    for (int i = 0; i < frame.lightCount; ++i) {
        constant LightUniforms& light = frame.lights[i];
        float3 offset = light.positionAndRange.xyz - world;
        float distance = length(offset);
        float range = light.positionAndRange.w;
        if (distance >= range)
            continue;
        float3 direction = offset / distance;
        float ratio = distance / range;
        float strength = 1.0 - ratio * ratio;
        if (light.directionAndOuter.w > -1.0)
            strength *= smoothstep(light.directionAndOuter.w, light.colorAndInner.w, dot(-direction, light.directionAndOuter.xyz));
        strength *= saturate(dot(normal, direction));
        result.diffuse += light.colorAndInner.rgb * strength;
        result.specular += light.colorAndInner.rgb * strength * pow(saturate(dot(normal, normalize(view + direction))), power);
    }
    if ((frame.options & FRAME_SPECULAR) == 0)
        result.specular = float3(0.0);
    return result;
}

vertex SurfaceInput meshVertex(uint vertexId [[vertex_id]], uint instanceId [[instance_id]], const device MeshVertex* vertices [[buffer(0)]],
                               const device InstanceUniforms* instances [[buffer(1)]], constant FrameUniforms& frame [[buffer(2)]])
{
    const device MeshVertex& source = vertices[vertexId];
    float4x4 transform = instances[instanceId].transform;
    float3x3 basis = float3x3(transform[0].xyz, transform[1].xyz, transform[2].xyz);
    float3x3 normalBasis = float3x3(cross(basis[1], basis[2]), cross(basis[2], basis[0]), cross(basis[0], basis[1]));
    SurfaceInput result;
    float4 world = transform * float4(float3(source.position), 1.0);
    result.position = frame.viewProjection * world;
    result.world = world.xyz;
    result.normal = normalBasis * float3(source.normal);
    result.tangent = basis * float3(source.tangent);
    result.bitangent = cross(result.normal, result.tangent) * source.handedness;
    result.uv = float2(source.uv);
    result.color = float4(source.color) / 255.0;
    return result;
}

float3 perturbNormal(SurfaceInput in, float3 normal, float4 encoded)
{
    if (dot(in.tangent, in.tangent) < 1.0e-8)
        return normal;
    float3 local;
    local.xy = encoded.rg * 2.0 - 1.0;
    local.z = sqrt(saturate(1.0 - dot(local.xy, local.xy)));
    return normalize(normalize(in.tangent) * local.x + normalize(in.bitangent) * local.y + normal * local.z);
}

fragment float4 meshFragment(SurfaceInput in [[stage_in]], constant FrameUniforms& frame [[buffer(2)]],
                             constant MaterialUniforms& material [[buffer(3)]], array<texture2d<float>, 4> diffuseMaps [[texture(0)]],
                             array<texture2d<float>, 4> normalMaps [[texture(4)]], array<texture2d<float>, 4> specularMaps [[texture(8)]],
                             texture2d<float> detailMap [[texture(12)]], texturecube<float> environment [[texture(13)]],
                             depth2d_array<float> shadows [[texture(14)]], texture2d<float> occlusion [[texture(15)]])
{
    float3 geometryNormal = normalize(in.normal);
    float3 color = float3(0.0);
    float coverage = 0.0;
    float3 emitted = float3(0.0);
    float3 gloss = float3(0.0);
    float power = 16.0;
    float mirror = 0.0;
    float3 normal = geometryNormal;
    for (int i = 0; i < material.layerCount; ++i) {
        constant LayerUniforms& layer = material.layers[i];
        float4 texel = diffuseMaps[i].sample(surfaceSampler, in.uv) * layer.diffuseColor;
        if (i == 0 && (layer.flags & LAYER_DETAIL_MAP) != 0)
            texel.rgb *= detailMap.sample(surfaceSampler, in.uv * layer.detailScale).rgb * 2.0;
        float alpha = saturate(texel.a);
        if (material.layerCount == 1 && material.alphaTest != 0 && material.opaque != 0)
            texel.rgb /= clamp(alpha, 0.3, 1.0);
        if (i == 0 && material.opaque != 0 && material.alphaTest == 0)
            alpha = 1.0;
        float3 layerGloss = (layer.flags & LAYER_SPECULAR_MAP) != 0 ? specularMaps[i].sample(surfaceSampler, in.uv).rgb : float3(0.0);
        layerGloss *= layer.specularColorAndPower.rgb;
        if ((layer.flags & LAYER_NORMAL_MAP) != 0 && (frame.options & FRAME_NORMAL_MAPS) != 0 && (i == 0 || alpha > 0.0))
            normal = perturbNormal(in, geometryNormal, normalMaps[i].sample(surfaceSampler, in.uv));
        if (i == 0 && material.reflective != 0 && material.layerCount > 1)
            texel.rgb *= 1.0 - saturate(luminance(layerGloss));
        bool emissive = (layer.flags & LAYER_EMISSIVE) != 0;
        color = mix(color, emissive ? float3(0.0) : texel.rgb, alpha);
        emitted = mix(emitted, emissive ? texel.rgb : float3(0.0), alpha);
        if ((layer.flags & LAYER_GLOW) != 0)
            emitted += texel.rgb * alpha * kGlowStrength;
        gloss = mix(gloss, layerGloss, alpha);
        power = mix(power, max(layer.specularColorAndPower.w, 1.0), alpha);
        mirror = i == 0 ? luminance(layerGloss) * alpha : mirror * (1.0 - alpha);
        coverage = coverage + (1.0 - coverage) * alpha;
    }
    if (kCutout && coverage <= max(material.alphaReference, 0.004))
        discard_fragment();
    Lighting lighting = computeLighting(in.world, normal, geometryNormal, power, material.opaque != 0 ? ambientVisibility(in.position, frame, occlusion) : 1.0, frame, shadows);
    if (material.reflective != 0) {
        float3 view = normalize(in.world - frame.eyeAndTime.xyz);
        float3 mirrored = environment.sample(clampSampler, reflect(view, normal), level(1.0)).rgb * frame.ambientColor.a;
        float amount = saturate(mirror);
        if (material.layerCount == 1)
            amount *= 0.12 + 0.88 * pow(1.0 - saturate(dot(-view, normal)), 5.0);
        color = material.layerCount == 1 ? mix(color * lighting.diffuse, mirrored, amount) : color * lighting.diffuse + mirrored * amount;
        coverage = max(coverage, amount * 0.6);
    } else {
        color *= lighting.diffuse;
    }
    color += emitted + lighting.specular * gloss;
    color = applyFog(color, in.world, frame);
    return float4(toDisplay(color, frame), (material.opaque != 0 ? 1.0 : coverage) * material.opacity);
}

struct ShadowInput {
    float4 position [[position]];
    float2 uv;
};

vertex ShadowInput shadowVertex(uint vertexId [[vertex_id]], uint instanceId [[instance_id]], const device MeshVertex* vertices [[buffer(0)]],
                                const device InstanceUniforms* instances [[buffer(1)]], constant float4x4& projection [[buffer(2)]])
{
    ShadowInput result;
    result.position = projection * instances[instanceId].transform * float4(float3(vertices[vertexId].position), 1.0);
    result.uv = float2(vertices[vertexId].uv);
    return result;
}

fragment void shadowFragment(ShadowInput in [[stage_in]], constant MaterialUniforms& material [[buffer(3)]],
                             texture2d<float> diffuseMap [[texture(0)]])
{
    if (material.alphaTest != 0 && diffuseMap.sample(surfaceSampler, in.uv).a < max(material.alphaReference, 0.3))
        discard_fragment();
}

struct TerrainInput {
    float4 position [[position]];
    float3 world;
    float3 normal;
    float2 cell;
};

float terrainHeight(texture2d<ushort> heights, int2 cell, int size)
{
    return float(heights.read(uint2(clamp(cell, 0, size - 1))).r) / 32.0;
}

vertex TerrainInput terrainVertex(uint vertexId [[vertex_id]], const device packed_ushort2* cells [[buffer(0)]],
                                  constant TerrainUniforms& terrain [[buffer(1)]], constant FrameUniforms& frame [[buffer(2)]],
                                  texture2d<ushort> heights [[texture(0)]])
{
    int2 cell = int2(ushort2(cells[vertexId]));
    float square = terrain.originAndSquare.w;
    float height = terrainHeight(heights, cell, terrain.size);
    float slopeX = terrainHeight(heights, cell + int2(1, 0), terrain.size) - terrainHeight(heights, cell - int2(1, 0), terrain.size);
    float slopeY = terrainHeight(heights, cell + int2(0, 1), terrain.size) - terrainHeight(heights, cell - int2(0, 1), terrain.size);
    TerrainInput result;
    result.world = float3(terrain.originAndSquare.xy + float2(cell) * square, terrain.originAndSquare.z + height);
    result.position = frame.viewProjection * float4(result.world, 1.0);
    result.normal = normalize(float3(-slopeX, -slopeY, 2.0 * square));
    result.cell = float2(cell);
    return result;
}

fragment float4 terrainFragment(TerrainInput in [[stage_in]], constant TerrainUniforms& terrain [[buffer(1)]], constant FrameUniforms& frame [[buffer(2)]],
                                texture2d<uint> layerIds [[texture(1)]], array<texture2d<float>, 8> diffuseMaps [[texture(2)]],
                                array<texture2d<float>, 8> detailMaps [[texture(10)]], array<texture2d<float>, 8> normalMaps [[texture(18)]],
                                depth2d_array<float> shadows [[texture(26)]], texture2d<float> occlusion [[texture(27)]])
{
    float2 base = in.cell - 0.5;
    int2 corner = int2(floor(base));
    float2 ratio = base - floor(base);
    float weights[BEAMNG_TERRAIN_LAYERS] = {};
    for (int i = 0; i < 4; ++i) {
        int2 offset = int2(i & 1, i >> 1);
        uint id = layerIds.read(uint2(clamp(corner + offset, 0, terrain.size - 1))).r;
        float2 share = mix(1.0 - ratio, ratio, float2(offset));
        weights[min(id, uint(BEAMNG_TERRAIN_LAYERS - 1))] += share.x * share.y;
    }
    float3 color = float3(0.0);
    float3 bump = float3(0.0, 0.0, 0.0);
    float distance = length(in.world - frame.eyeAndTime.xyz);
    for (int i = 0; i < terrain.layerCount; ++i) {
        if (weights[i] <= 0.0)
            continue;
        constant TerrainLayerUniforms& layer = terrain.layers[i];
        float3 texel = diffuseMaps[i].sample(surfaceSampler, in.world.xy / layer.sizes.x, gradient2d(dfdx(in.world.xy) / layer.sizes.x, dfdy(in.world.xy) / layer.sizes.x)).rgb;
        float2 detailUv = in.world.xy / layer.sizes.y;
        float2 dx = dfdx(in.world.xy) / layer.sizes.y;
        float2 dy = dfdy(in.world.xy) / layer.sizes.y;
        float fade = saturate(1.0 - distance / max(layer.sizes.z, 0.01));
        if (fade > 0.0 && layer.strengths.y > 0.0)
            texel += (detailMaps[i].sample(surfaceSampler, detailUv, gradient2d(dx, dy)).rgb * 2.0 - 1.0) * layer.strengths.x * fade;
        if (fade > 0.0 && layer.strengths.z > 0.0 && (frame.options & FRAME_NORMAL_MAPS) != 0) {
            float4 encoded = normalMaps[i].sample(surfaceSampler, detailUv, gradient2d(dx, dy));
            float2 slope = encoded.rg * 2.0 - 1.0;
            bump += float3(slope * fade, 0.0) * weights[i];
        }
        color += saturate(texel) * weights[i];
    }
    float3 geometryNormal = normalize(in.normal);
    float3 normal = normalize(geometryNormal + bump);
    Lighting lighting = computeLighting(in.world, normal, geometryNormal, 16.0, ambientVisibility(in.position, frame, occlusion), frame, shadows);
    return float4(toDisplay(applyFog(color * lighting.diffuse, in.world, frame), frame), 1.0);
}

struct SkyInput {
    float4 position [[position]];
    float2 clip;
};

vertex SkyInput skyVertex(uint vertexId [[vertex_id]])
{
    SkyInput result;
    result.clip = float2(float((vertexId << 1) & 2), float(vertexId & 2)) * 2.0 - 1.0;
    result.position = float4(result.clip, 1.0, 1.0);
    return result;
}

float vernierScale(float cosine)
{
    float x = 1.0 - cosine;
    return 0.25 * exp(-0.00287 + x * (0.459 + x * (3.83 + x * (-6.80 + x * 5.25))));
}

fragment float4 skyFragment(SkyInput in [[stage_in]], constant FrameUniforms& frame [[buffer(2)]])
{
    float4 target = frame.inverseViewProjection * float4(in.clip, 0.5, 1.0);
    float3 direction = normalize(target.xyz / target.w - frame.eyeAndTime.xyz);
    float3 upward = normalize(float3(direction.xy, max(direction.z, 0.0)));
    float3 light = frame.sunDirection.xyz;
    float3 end = upward * (200000.0 / 6378000.0) + float3(0.0, 0.0, 1.0);
    float3 start = float3(0.0, 0.0, 1.0);
    float3 ray = end - start;
    float span = length(ray);
    ray /= span;
    float scale = frame.skyWavelengths.w;
    float scaleOverDepth = scale / 0.25;
    float startOffset = vernierScale(ray.z);
    float3 stride = ray * span * 0.5;
    float3 point = start + stride * 0.5;
    float3 front = float3(0.0);
    for (int i = 0; i < 2; ++i) {
        float height = length(point);
        float depth = exp(scaleOverDepth * (1.0 - height));
        float scatter = startOffset + depth * (vernierScale(dot(light, point) / height) - vernierScale(dot(ray, point) / height));
        front += exp(-scatter * (frame.skyWavelengths.xyz * frame.skyScattering.y + frame.skyScattering.w)) * depth * span * 0.5 * scale;
        point += stride;
    }
    float3 rayleigh = front * frame.skyWavelengths.xyz * frame.skyScattering.x;
    if (frame.skyColorize.a > 0.0)
        rayleigh = luminance(rayleigh) * frame.skyColorize.a * frame.skyColorize.rgb;
    float3 mie = front * frame.skyScattering.z;
    float cosine = -dot(light, upward);
    const float g = -0.991;
    float phase = 1.5 * ((1.0 - g * g) / (2.0 + g * g)) * (1.0 + cosine * cosine) / pow(abs(1.0 + g * g - 2.0 * g * cosine), 1.5);
    float3 color = rayleigh + phase * mie;
    return float4(toDisplay(color, frame), 1.0);
}

struct CloudInput {
    float4 position [[position]];
    float2 uv0;
    float2 uv1;
    float2 uv2;
    float3 local;
};

vertex CloudInput cloudVertex(uint vertexId [[vertex_id]], constant FrameUniforms& frame [[buffer(2)]])
{
    const int cells = 48;
    int quad = int(vertexId / 6);
    int2 corners[6] = {int2(0, 0), int2(1, 0), int2(0, 1), int2(0, 1), int2(1, 0), int2(1, 1)};
    float2 uv = float2(int2(quad % cells, quad / cells) + corners[vertexId % 6]) / float(cells);
    float2 flat = uv * 2.0 - 1.0;
    float height = (cos(length(flat)) - cos(1.0) - 0.01) * frame.cloudScale12HeightCoverage.z;
    CloudInput result;
    result.local = float3(flat, height);
    result.position = frame.viewProjection * float4(frame.eyeAndTime.xyz + result.local * 100.0, 1.0);
    result.position.z = result.position.w;
    uv += 0.5;
    result.uv0 = uv * frame.cloudOffset2AndScale0.z + frame.cloudOffsets01.xy;
    result.uv1 = uv * frame.cloudScale12HeightCoverage.x + frame.cloudOffsets01.zw;
    result.uv2 = uv * frame.cloudScale12HeightCoverage.y + frame.cloudOffset2AndScale0.xy;
    return result;
}

fragment float4 cloudFragment(CloudInput in [[stage_in]], constant FrameUniforms& frame [[buffer(2)]], texture2d<float> clouds [[texture(0)]])
{
    float coverage = frame.cloudScale12HeightCoverage.w;
    float4 base = clouds.sample(surfaceSampler, in.uv0);
    float4 noise1 = normalize((clouds.sample(surfaceSampler, in.uv1) - 0.5) * 2.0);
    float4 noise2 = normalize((clouds.sample(surfaceSampler, in.uv2) - 0.5) * 2.0);
    float3 noise = normalize(noise1 + noise2).xyz;
    float noiseHeight = noise1.a * noise2.a * (coverage * 0.5 + 0.5);
    float3 normal = normalize(normalize(base.xyz * 2.0 - 1.0) + noise);
    float3 light = frame.sunDirection.xyz;
    float3 view = normalize(float3(-in.local.xy, in.local.z));
    float incidence = dot(normal, float3(-light.xy, light.z));
    float wrapped = saturate(incidence * 0.5 + 0.5);
    float term = saturate(wrapped + (1.0 - incidence) * incidence) * 0.5;
    float angle = dot(light, view);
    term *= 0.75 * (1.0 + angle * angle);
    float3 color = frame.cloudColorAndExposure.rgb * mix(frame.ambientColor.rgb, frame.sunColor.rgb, term) * frame.cloudColorAndExposure.w;
    float bias = (coverage - 0.5) * 2.0;
    float alpha = (base.a + bias + noiseHeight) / (1.0 + bias);
    alpha = saturate(alpha * pow(saturate(coverage), 0.25));
    float distance = saturate(pow(max(in.local.z, 0.0), 2.0));
    return float4(toDisplay(color, frame), alpha * distance * distance);
}

struct GrassInput {
    float4 position [[position]];
    float3 world;
    float2 uv;
    float fade;
};

vertex GrassInput grassVertex(uint vertexId [[vertex_id]], uint instanceId [[instance_id]], const device GrassUniforms* blades [[buffer(0)]],
                              constant float4& fade [[buffer(1)]], constant FrameUniforms& frame [[buffer(2)]])
{
    float2 corners[6] = {float2(0, 0), float2(1, 0), float2(0, 1), float2(0, 1), float2(1, 0), float2(1, 1)};
    float2 corner = corners[vertexId];
    float4 blade = blades[instanceId].positionAndSize;
    float sway = sin(frame.eyeAndTime.w * 1.7 + blade.x + blade.y) * 0.06 * blade.w * corner.y;
    GrassInput result;
    result.world = blade.xyz + (frame.cameraRight.xyz * (corner.x - 0.5) + float3(0.0, 0.0, 1.0) * corner.y) * blade.w + float3(sway, sway * 0.5, 0.0);
    result.position = frame.viewProjection * float4(result.world, 1.0);
    result.uv = float2(corner.x, 1.0 - corner.y);
    result.fade = 1.0 - saturate((distance(frame.eyeAndTime.xyz, blade.xyz) - fade.x) / max(fade.y - fade.x, 0.01));
    if (result.fade <= 0.0)
        result.position = float4(0.0, 0.0, -1.0, 1.0);
    return result;
}

fragment float4 grassFragment(GrassInput in [[stage_in]], constant FrameUniforms& frame [[buffer(2)]], texture2d<float> diffuseMap [[texture(0)]],
                              depth2d_array<float> shadows [[texture(1)]])
{
    float4 texel = diffuseMap.sample(clampSampler, in.uv);
    if (texel.a * in.fade < 0.4)
        discard_fragment();
    Lighting lighting = computeLighting(in.world, float3(0.0, 0.0, 1.0), float3(0.0, 0.0, 1.0), 16.0, 1.0, frame, shadows);
    return float4(toDisplay(applyFog(texel.rgb * lighting.diffuse, in.world, frame), frame), 1.0);
}

struct SpriteInput {
    float4 position [[position]];
    float2 uv;
    float depth;
    float softness;
    float4 color;
};

vertex SpriteInput spriteVertex(uint vertexId [[vertex_id]], uint instanceId [[instance_id]], const device SpriteUniforms* sprites [[buffer(0)]],
                                constant FrameUniforms& frame [[buffer(2)]])
{
    float2 corners[6] = {float2(0, 0), float2(1, 0), float2(0, 1), float2(0, 1), float2(1, 0), float2(1, 1)};
    const device SpriteUniforms& sprite = sprites[instanceId];
    float2 corner = corners[vertexId];
    float2 local = corner - 0.5;
    float2 turned = float2(local.x * sprite.rotation.x - local.y * sprite.rotation.y, local.x * sprite.rotation.y + local.y * sprite.rotation.x);
    float3 world = sprite.positionAndSize.xyz + (frame.cameraRight.xyz * turned.x + frame.cameraUp.xyz * turned.y) * sprite.positionAndSize.w;
    SpriteInput result;
    result.position = frame.viewProjection * float4(world, 1.0);
    result.uv = float2(corner.x, 1.0 - corner.y);
    result.color = sprite.color;
    result.depth = result.position.w;
    result.softness = sprite.rotation.z;
    return result;
}

fragment float4 spriteFragment(SpriteInput in [[stage_in]], constant FrameUniforms& frame [[buffer(2)]], texture2d<float> image [[texture(0)]],
                               texture2d<float> prepass [[texture(1)]])
{
    float4 color = image.sample(clampSampler, in.uv) * in.color;
    if ((frame.options & FRAME_PREPASS) != 0 && in.softness > 0.0) {
        float behind = prepass.sample(clampSampler, in.position.xy * frame.screen.xy).a * frame.screen.w;
        color.a *= saturate((behind - in.depth) / in.softness);
    }
    return color;
}

struct ColoredInput {
    float4 position [[position]];
    float4 color;
    float2 uv;
};

vertex ColoredInput coloredVertex(uint vertexId [[vertex_id]], const device ColoredVertex* vertices [[buffer(0)]], constant FrameUniforms& frame [[buffer(2)]])
{
    ColoredInput result;
    result.position = frame.viewProjection * vertices[vertexId].position;
    result.color = vertices[vertexId].color;
    result.uv = vertices[vertexId].coordinates.xy;
    return result;
}

fragment float4 coloredFragment(ColoredInput in [[stage_in]])
{
    return in.color;
}

fragment float4 markFragment(ColoredInput in [[stage_in]], texture2d<float> image [[texture(0)]])
{
    float4 texel = image.sample(surfaceSampler, in.uv);
    return float4(texel.rgb * in.color.rgb, texel.a * in.color.a);
}
