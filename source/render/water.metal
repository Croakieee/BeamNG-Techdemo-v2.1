
struct WaterInput {
    float4 position [[position]];
    float3 world;
    float3 slopeX;
    float3 slopeY;
    float depth;
};

float waveHeight(float2 point, float time, constant WaterUniforms& water)
{
    float height = 0.0;
    for (int i = 0; i < 3; ++i)
        height += water.waves[i].w * sin(time * water.waves[i].z + dot(point, water.waves[i].xy));
    return height;
}

vertex WaterInput waterVertex(uint vertexId [[vertex_id]], constant WaterUniforms& water [[buffer(1)]], constant FrameUniforms& frame [[buffer(2)]])
{
    float2 corners[6] = {float2(0, 0), float2(1, 0), float2(0, 1), float2(0, 1), float2(1, 0), float2(1, 1)};
    uint cell = vertexId / 6;
    uint2 cells = uint2(water.grid.xy);
    float2 corner = (float2(cell % cells.x, cell / cells.x) + corners[vertexId % 6]) / float2(cells) - 0.5;
    float3 world = water.surface.xyz + float3(corner * water.size.xy, 0.0);
    float time = frame.eyeAndTime.w;
    float distance = length(world - frame.eyeAndTime.xyz);
    float fade = (1.0 - clamp(distance, 1.0, water.grid.z) / water.grid.z) * saturate((distance - 0.5) / 10.0);
    WaterInput result;
    result.slopeX = float3(1.0, 0.0, 0.0);
    result.slopeY = float3(0.0, 1.0, 0.0);
    for (int i = 0; i < 3; ++i) {
        float4 wave = water.waves[i];
        float slope = fade * wave.w * cos(dot(wave.xy, world.xy) + frame.eyeAndTime.w * wave.z);
        result.slopeX.z += slope * wave.x;
        result.slopeY.z += slope * wave.y;
    }
    world.z += waveHeight(world.xy, time, water) * fade;
    result.world = world;
    result.position = frame.viewProjection * float4(world, 1.0);
    result.depth = result.position.w;
    return result;
}

constexpr sampler depthSampler(filter::nearest, address::clamp_to_edge);

float viewDepth(depth2d<float> depths, float2 uv, constant FrameUniforms& frame)
{
    float nearClip = frame.screen.z;
    float farClip = frame.screen.w;
    float depth = depths.sample(depthSampler, uv);
    return nearClip * farClip / (farClip - depth * (farClip - nearClip));
}

float2 rippleCoordinates(float2 point, float time, float4 ripple, float4 motion)
{
    float2 uv = point * ripple.zw + ripple.xy * time * motion.x;
    return float2(motion.y * uv.x - motion.z * uv.y, motion.z * uv.x + motion.y * uv.y);
}

fragment float4 waterFragment(WaterInput in [[stage_in]], constant WaterUniforms& water [[buffer(1)]], constant FrameUniforms& frame [[buffer(2)]],
                              texture2d<float> rippleMap [[texture(0)]], texture2d<float> refraction [[texture(1)]], depth2d<float> depths [[texture(2)]],
                              texture2d<float> reflection [[texture(3)]], texturecube<float> environment [[texture(4)]],
                              texture2d<float> foamMap [[texture(5)]], texture2d<float> gradient [[texture(6)]])
{
    float time = frame.eyeAndTime.w;
    float3 bump = float3(0.0);
    for (int i = 0; i < 3; ++i) {
        float4 texel = rippleMap.sample(surfaceSampler, rippleCoordinates(in.world.xy, time, water.ripples[i], water.rippleMotions[i]));
        bump += (texel.rgb * 2.0 - 1.0) * water.rippleMotions[i].w;
    }
    bump = mix(float3(0.0, 0.0, 1.0), normalize(bump), water.surface.w);
    float3 normal = bump.x * in.slopeX + bump.y * in.slopeY + bump.z * cross(in.slopeX, in.slopeY);

    float2 screen = in.position.xy * frame.screen.xy;
    bool ready = water.options.x > 0.0;
    float straight = ready ? max(viewDepth(depths, screen, frame) - in.depth, 0.0) : water.size.z;
    float reach = saturate((in.depth - water.distortion.x) / water.distortion.y);
    float distortion = reach * saturate(straight / water.distortion.z);
    float2 bent = screen + normal.xy * distortion / in.depth;
    float deep = straight;
    if (ready) {
        deep = viewDepth(depths, bent, frame) - in.depth;
        if (deep < straight && deep >= 0.0) {
            distortion = reach * saturate(deep / water.distortion.z);
            bent = screen + normal.xy * distortion / in.depth;
            deep = viewDepth(depths, bent, frame) - in.depth;
        }
        if (deep < 0.1) {
            bent = screen;
            deep = straight;
            distortion = 0.0;
        }
    }
    float3 below = ready ? refraction.sample(clampSampler, bent).rgb : float3(0.0);
    if (frame.eyeAndTime.z < in.world.z)
        return float4(below, 1.0);

    float3 ambient = water.options.y > 0.0 ? float3(1.0) : frame.ambientColor.rgb;
    float3 view = normalize(in.world - frame.eyeAndTime.xyz);
    float facing = saturate(dot(-view, normal));
    float3 sky = environment.sample(clampSampler, reflect(view, normal)).rgb * frame.ambientColor.a;
    float3 mirrored = water.options.z > 0.0 ? reflection.sample(clampSampler, screen + normal.xy * distortion / in.depth).rgb : sky;
    mirrored = mix(mirrored, sky, facing);

    below *= 1.0 - saturate(deep / water.fog.z) * water.fog.w;
    float murk = 1.0 - saturate(exp(-water.fog.x * max(deep - water.fog.y, 0.0)));
    float3 base = water.color.rgb * gradient.sample(clampSampler, float2(saturate(deep / water.options.w), 0.5)).rgb * ambient;
    float fresnel = water.fresnel.x + (1.0 - water.fresnel.x) * pow(1.0 - facing, water.fresnel.y);
    fresnel *= murk * saturate(in.depth - 0.1) * water.fresnel.z;
    float3 color = mix(mix(below, base, murk), mirrored, fresnel);

    float shine = pow(saturate(dot(normal, normalize(frame.sunDirection.xyz - view))), water.specular.w) * saturate(deep * 0.5);
    color += water.specular.rgb * (water.options.y > 0.0 ? float3(1.0) : frame.sunColor.rgb) * shine;

    float2 shift = normal.xy * water.foam.w;
    float4 foam = float4(0.0);
    for (int i = 0; i < 2; ++i) {
        float4 layer = water.foamLayers[i];
        foam += foamMap.sample(surfaceSampler, in.world.xy * layer.zw + layer.xy * time + shift);
    }
    foam = saturate(foam);
    foam.rgb = mix(foam.rgb, ambient, water.foam.z);
    float shallow = saturate(deep / water.foam.y);
    float cover = 1.0 - shallow * shallow;
    if (cover > 0.8)
        cover -= cover * (cover - 0.8) / 0.2;
    cover *= water.foam.x * foam.a;
    color += foam.rgb * water.foam.x * cover * foam.a;
    return float4(toDisplay(applyFog(color, in.world, frame), frame), 1.0);
}

fragment float4 underwaterFragment(SkyInput in [[stage_in]], constant WaterUniforms& water [[buffer(1)]], constant FrameUniforms& frame [[buffer(2)]],
                                   depth2d<float> depths [[texture(2)]], texture2d<float> gradient [[texture(6)]])
{
    float2 uv = float2(in.clip.x, -in.clip.y) * 0.5 + 0.5;
    float4 target = frame.inverseViewProjection * float4(in.clip, 1.0, 1.0);
    float3 ray = normalize(target.xyz / target.w - frame.eyeAndTime.xyz);
    float distance = viewDepth(depths, uv, frame) / max(dot(ray, frame.cameraForward.xyz), 0.01);
    float room = water.surface.z - frame.eyeAndTime.z;
    if (ray.z > 0.0)
        distance = min(distance, room / max(ray.z, 0.0001));
    float murk = 1.0 - saturate(exp(-water.fog.x * max(distance - water.fog.y, 0.0)));
    float wet = 1.0 - saturate((room - ray.z * distance) / water.fog.z) * water.fog.w;
    float3 color = water.underwater.rgb * gradient.sample(clampSampler, float2(saturate(distance / water.options.w), 0.5)).rgb * frame.ambientColor.rgb;
    float cover = 1.0 - wet * (1.0 - murk);
    return float4(toDisplay(color * murk / max(cover, 0.0001), frame), cover);
}
