layout(binding = 26) uniform sampler2DArrayShadow shadows;
layout(binding = 27) uniform sampler2D occlusion;

struct Lighting {
    vec3 diffuse;
    vec3 specular;
};

float ambientVisibility(vec4 position)
{
    return (frame.options & FRAME_OCCLUSION) != 0u ? 1.0 - texture(occlusion, position.xy * frame.screen.xy).r : 1.0;
}

float sunVisibility(vec3 world, vec3 normal)
{
    float depth = dot(world - frame.eyeAndTime.xyz, frame.cameraForward.xyz);
    if ((frame.options & FRAME_SHADOWS) == 0u)
        return 1.0;
    int cascade = int(dot(vec4(greaterThan(vec4(depth), frame.cascadeEnds)), vec4(1.0)));
    if (cascade >= BEAMNG_CASCADES)
        return 1.0;
    float texel = frame.cascadeEnds[cascade] * 0.0015;
    vec3 position = (frame.shadowMatrices[cascade] * vec4(world + normal * texel, 1.0)).xyz;
    vec2 uv = position.xy * vec2(0.5, -0.5) + 0.5;
    float size = 1.0 / float(textureSize(shadows, 0).x);
    float lit = 0.0;
    int taps = frame.shadowTaps;
    float middle = float(taps - 1) * 0.5;
    for (int y = 0; y < taps; ++y)
        for (int x = 0; x < taps; ++x)
            lit += textureGrad(shadows, vec4(uv + (vec2(x, y) - middle) * size, float(cascade), position.z - 0.0002), vec2(0.0), vec2(0.0));
    float visible = lit / float(taps * taps);
    float fade = cascade == BEAMNG_CASCADES - 1 ? smoothstep(0.8, 1.0, depth / frame.cascadeEnds.w) : 0.0;
    return mix(visible, 1.0, fade);
}

Lighting computeLighting(vec3 world, vec3 normal, vec3 geometryNormal, float power, float ambient)
{
    vec3 view = normalize(frame.eyeAndTime.xyz - world);
    Lighting result;
    float incidence = saturate(dot(normal, frame.sunDirection.xyz)) * smoothstep(-0.05, 0.1, dot(geometryNormal, frame.sunDirection.xyz));
    float visible = incidence > 0.0 ? sunVisibility(world, geometryNormal) : 0.0;
    vec3 sun = frame.sunColor.rgb * incidence * visible;
    vec3 halfway = normalize(view + frame.sunDirection.xyz);
    result.diffuse = frame.ambientColor.rgb * (0.85 + 0.15 * normal.z) * ambient + sun;
    result.specular = sun * pow(saturate(dot(normal, halfway)), power);
    for (int i = 0; i < frame.lightCount; ++i) {
        vec4 positionAndRange = frame.lights[i].positionAndRange;
        vec4 directionAndOuter = frame.lights[i].directionAndOuter;
        vec4 colorAndInner = frame.lights[i].colorAndInner;
        vec3 offset = positionAndRange.xyz - world;
        float range = length(offset);
        if (range >= positionAndRange.w)
            continue;
        vec3 direction = offset / range;
        float ratio = range / positionAndRange.w;
        float strength = 1.0 - ratio * ratio;
        if (directionAndOuter.w > -1.0)
            strength *= smoothstep(directionAndOuter.w, colorAndInner.w, dot(-direction, directionAndOuter.xyz));
        strength *= saturate(dot(normal, direction));
        result.diffuse += colorAndInner.rgb * strength;
        result.specular += colorAndInner.rgb * strength * pow(saturate(dot(normal, normalize(view + direction))), power);
    }
    if ((frame.options & FRAME_SPECULAR) == 0u)
        result.specular = vec3(0.0);
    return result;
}
