#include "frame.glsl"
#include "lighting.glsl"

layout(std140, binding = 1) uniform MaterialBlock { MaterialUniforms material; };
layout(binding = 0) uniform sampler2D diffuseMaps[4];
layout(binding = 4) uniform sampler2D normalMaps[4];
layout(binding = 8) uniform sampler2D specularMaps[4];
layout(binding = 12) uniform sampler2D detailMap;
layout(binding = 13) uniform samplerCube environment;

in Surface {
    vec3 world;
    vec3 normal;
    vec3 tangent;
    vec3 bitangent;
    vec2 uv;
} surface;

out vec4 result;

const float kGlowStrength = 3.0;

vec3 perturbNormal(vec3 normal, vec4 encoded)
{
    if (dot(surface.tangent, surface.tangent) < 1.0e-8)
        return normal;
    vec3 local;
    local.xy = encoded.rg * 2.0 - 1.0;
    local.z = sqrt(saturate(1.0 - dot(local.xy, local.xy)));
    return normalize(normalize(surface.tangent) * local.x + normalize(surface.bitangent) * local.y + normal * local.z);
}

void main()
{
    vec3 geometryNormal = normalize(surface.normal);
    vec3 color = vec3(0.0);
    vec3 emitted = vec3(0.0);
    vec3 gloss = vec3(0.0);
    vec3 normal = geometryNormal;
    float coverage = 0.0;
    float power = 16.0;
    float mirror = 0.0;
    for (int i = 0; i < material.layerCount; ++i) {
        LayerUniforms layer = material.layers[i];
        vec4 texel = texture(diffuseMaps[i], surface.uv) * layer.diffuseColor;
        if (i == 0 && (layer.flags & LAYER_DETAIL_MAP) != 0u)
            texel.rgb *= texture(detailMap, surface.uv * layer.detailScale).rgb * 2.0;
        float alpha = saturate(texel.a);
        if (material.layerCount == 1 && material.alphaTest != 0 && material.opaque != 0)
            texel.rgb /= clamp(alpha, 0.3, 1.0);
        if (i == 0 && material.opaque != 0 && material.alphaTest == 0)
            alpha = 1.0;
        vec3 layerGloss = (layer.flags & LAYER_SPECULAR_MAP) != 0u ? texture(specularMaps[i], surface.uv).rgb : vec3(0.0);
        layerGloss *= layer.specularColorAndPower.rgb;
        vec4 encoded = texture(normalMaps[i], surface.uv);
        if ((layer.flags & LAYER_NORMAL_MAP) != 0u && (frame.options & FRAME_NORMAL_MAPS) != 0u && (i == 0 || alpha > 0.0))
            normal = perturbNormal(geometryNormal, encoded);
        if (i == 0 && material.reflective != 0 && material.layerCount > 1)
            texel.rgb *= 1.0 - saturate(luminance(layerGloss));
        bool emissive = (layer.flags & LAYER_EMISSIVE) != 0u;
        color = mix(color, emissive ? vec3(0.0) : texel.rgb, alpha);
        emitted = mix(emitted, emissive ? texel.rgb : vec3(0.0), alpha);
        if ((layer.flags & LAYER_GLOW) != 0u)
            emitted += texel.rgb * alpha * kGlowStrength;
        gloss = mix(gloss, layerGloss, alpha);
        power = mix(power, max(layer.specularColorAndPower.w, 1.0), alpha);
        mirror = i == 0 ? luminance(layerGloss) * alpha : mirror * (1.0 - alpha);
        coverage = coverage + (1.0 - coverage) * alpha;
    }
    if (material.alphaTest != 0 && coverage <= max(material.alphaReference, 0.004))
        discard;
    Lighting lighting = computeLighting(surface.world, normal, geometryNormal, power, material.opaque != 0 ? ambientVisibility(gl_FragCoord) : 1.0);
    if (material.reflective != 0) {
        vec3 view = normalize(surface.world - frame.eyeAndTime.xyz);
        vec3 mirrored = textureLod(environment, reflect(view, normal), 1.0).rgb * frame.ambientColor.a;
        float amount = saturate(mirror);
        if (material.layerCount == 1)
            amount *= 0.12 + 0.88 * pow(1.0 - saturate(dot(-view, normal)), 5.0);
        color = material.layerCount == 1 ? mix(color * lighting.diffuse, mirrored, amount) : color * lighting.diffuse + mirrored * amount;
        coverage = max(coverage, amount * 0.6);
    } else {
        color *= lighting.diffuse;
    }
    color += emitted + lighting.specular * gloss;
    color = applyFog(color, surface.world);
    result = vec4(toDisplay(color), (material.opaque != 0 ? 1.0 : coverage) * material.opacity);
}
