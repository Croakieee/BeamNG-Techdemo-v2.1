constexpr sampler pointSampler(filter::nearest, address::clamp_to_edge);
constexpr sampler smoothSampler(filter::linear, address::clamp_to_edge);
constexpr sampler noiseSampler(filter::linear, address::repeat);

constant float3 kBrightLuminance = float3(0.3125, 0.6154, 0.0721);
constant float3 kRelativeLuminance = float3(0.2126, 0.7152, 0.0722);
constant float3 kRodLuminance = float3(0.2125, 0.7154, 0.0721);
constant float kSkyDepth = 0.999;

struct ScreenInput {
    float4 position [[position]];
    float2 uv;
};

vertex ScreenInput screenVertex(uint vertexId [[vertex_id]])
{
    float2 corner = float2(float((vertexId << 1) & 2), float(vertexId & 2));
    ScreenInput result;
    result.position = float4(corner * 2.0 - 1.0, 0.0, 1.0);
    result.uv = float2(corner.x, 1.0 - corner.y);
    return result;
}

float2 texelOf(texture2d<float> image)
{
    return 1.0 / float2(image.get_width(), image.get_height());
}

float4 prepassValue(float3 world, float3 normal, constant FrameUniforms& frame)
{
    float depth = dot(world - frame.eyeAndTime.xyz, frame.cameraForward.xyz) / frame.screen.w;
    float3 local = float3(dot(normal, frame.cameraRight.xyz), dot(normal, frame.cameraForward.xyz), dot(normal, frame.cameraUp.xyz));
    return float4(normalize(local), depth);
}

fragment float4 meshPrepassFragment(SurfaceInput in [[stage_in]], constant FrameUniforms& frame [[buffer(2)]],
                                    constant MaterialUniforms& material [[buffer(3)]], texture2d<float> diffuseMap [[texture(0)]])
{
    if (material.alphaTest != 0 && material.layerCount == 1 && diffuseMap.sample(surfaceSampler, in.uv).a < max(material.alphaReference, 0.004))
        discard_fragment();
    return prepassValue(in.world, in.normal, frame);
}

fragment float4 terrainPrepassFragment(TerrainInput in [[stage_in]], constant FrameUniforms& frame [[buffer(2)]])
{
    return prepassValue(in.world, in.normal, frame);
}

constant float3 kOcclusionDirections[32] = {
    float3(0.295184, 0.077723, 0.068429), float3(-0.271976, -0.365221, -0.838363), float3(0.547713, 0.467576, 0.488515),
    float3(0.662808, -0.031733, -0.584758), float3(-0.025717, 0.218955, -0.657094), float3(-0.310153, -0.365223, -0.370701),
    float3(-0.101407, -0.006313, -0.747665), float3(-0.769138, 0.360399, -0.086847), float3(-0.271988, -0.275140, -0.905353),
    float3(0.096740, -0.566901, 0.700151), float3(0.562872, -0.735136, -0.094647), float3(0.379877, 0.359278, 0.190061),
    float3(0.519064, -0.023055, 0.405068), float3(-0.301036, 0.114696, -0.088885), float3(-0.282922, 0.598305, 0.487214),
    float3(-0.181859, 0.251670, -0.679702), float3(-0.191463, -0.635818, -0.512919), float3(-0.293655, 0.427423, 0.078921),
    float3(-0.267983, 0.680534, -0.132880), float3(0.139611, 0.319637, 0.477439), float3(-0.352086, 0.311040, 0.653913),
    float3(0.321032, 0.805279, 0.487345), float3(0.073516, 0.820734, -0.414183), float3(-0.155324, 0.589983, -0.411460),
    float3(0.335976, 0.170782, -0.527627), float3(0.463460, -0.355658, -0.167689), float3(0.222654, 0.596550, -0.769406),
    float3(0.922138, -0.042070, 0.147555), float3(-0.727050, -0.329192, 0.369826), float3(-0.090731, 0.533820, 0.463767),
    float3(-0.323457, -0.876559, -0.238524), float3(-0.663277, -0.372384, -0.342856)
};

float ringOcclusion(float3 origin, float3 normal, float3 noise, float4 ring, constant OcclusionUniforms& settings, int first, int last,
                    texture2d<float> prepass)
{
    float farClip = settings.projection.z;
    float3 radius = float3(ring.x / (origin.z * farClip) * settings.projection.xy, ring.x / farClip);
    float minimum = radius.z * ring.z;
    float maximum = radius.z * ring.w;
    float total = 0.0;
    for (int i = first; i < last; ++i) {
        float3 direction = reflect(kOcclusionDirections[i], noise);
        direction *= sign(dot(direction, normal));
        float3 point = origin + radius * float3(direction.x, -direction.z, direction.y);
        float4 occluder = prepass.sample(pointSampler, point.xy);
        float difference = point.z - occluder.a;
        if (difference < 0.0 || difference < minimum || difference > maximum)
            continue;
        float facing = dot(occluder.xyz, direction);
        float weight = facing > 0.0 ? dot(occluder.xyz, normal) * facing : 1.0;
        weight *= 1.0 - (facing * 0.5 + 0.5);
        total += (1.0 - pow(saturate(difference / maximum), 0.1)) * weight;
    }
    return ring.y * total / float(last - first);
}

fragment float4 occlusionFragment(ScreenInput in [[stage_in]], constant OcclusionUniforms& settings [[buffer(0)]], texture2d<float> prepass [[texture(0)]],
                                  texture2d<float> noise [[texture(1)]])
{
    float4 center = prepass.sample(pointSampler, in.uv);
    if (center.a >= kSkyDepth)
        return float4(0.0);
    float3 mirror = normalize(noise.sample(noiseSampler, in.position.xy * texelOf(noise)).xyz * 2.0 - 1.0);
    int nearCount = int(settings.counts.x);
    int totalCount = int(settings.counts.y);
    float3 origin = float3(in.uv, center.a);
    float close = ringOcclusion(origin, center.xyz, mirror, settings.nearRing, settings, 0, nearCount, prepass);
    float wide = ringOcclusion(origin, center.xyz, mirror, settings.farRing, settings, nearCount, totalCount, prepass);
    return float4(saturate(max(close, wide) * settings.projection.w));
}

constant float4 kBlurKernel = float4(0.175, 0.275, 0.375, 0.475);

fragment float4 occlusionBlurFragment(ScreenInput in [[stage_in]], constant float4& settings [[buffer(0)]], texture2d<float> occlusion [[texture(0)]],
                                      texture2d<float> prepass [[texture(1)]])
{
    float4 center = prepass.sample(pointSampler, in.uv);
    float2 stride = settings.xy * texelOf(occlusion);
    float sum = occlusion.sample(smoothSampler, in.uv).r * 0.5;
    float total = 0.5;
    for (int side = -1; side <= 1; side += 2) {
        for (int i = 0; i < 4; ++i) {
            float2 uv = in.uv + stride * (3.5 - float(i)) * float(side);
            float4 tap = prepass.sample(pointSampler, uv);
            if (abs(tap.a - center.a) >= settings.z || dot(tap.xyz, center.xyz) <= settings.w)
                continue;
            sum += occlusion.sample(smoothSampler, uv).r * kBlurKernel[i];
            total += kBlurKernel[i];
        }
    }
    return float4(sum / total);
}

fragment float4 focusShrinkFragment(ScreenInput in [[stage_in]], constant FocusUniforms& focus [[buffer(0)]], texture2d<float> scene [[texture(0)]],
                                    texture2d<float> prepass [[texture(1)]])
{
    float2 texel = texelOf(scene);
    float3 color = float3(0.0);
    float blur = 0.0;
    for (int row = 0; row < 4; ++row) {
        for (int column = 0; column < 4; ++column) {
            float2 uv = in.uv + (float2(column, row) - 1.5) * texel;
            color += scene.sample(smoothSampler, uv).rgb / 16.0;
            float depth = prepass.sample(pointSampler, uv).a;
            blur = max(blur, clamp(focus.nearEquation.x * depth + focus.nearEquation.y, 0.0, focus.nearEquation.z));
        }
    }
    return float4(color, blur);
}

fragment float4 focusBlurFragment(ScreenInput in [[stage_in]], constant float4& direction [[buffer(0)]], texture2d<float> image [[texture(0)]])
{
    float2 stride = direction.xy * texelOf(image);
    float4 sum = float4(0.0);
    for (int side = -1; side <= 1; side += 2)
        for (int i = 0; i < 4; ++i)
            sum += image.sample(smoothSampler, in.uv + stride * (3.5 - float(i)) * float(side)) * kBlurKernel[i] * 0.5 / 1.3;
    return sum;
}

fragment float4 focusCircleFragment(ScreenInput in [[stage_in]], texture2d<float> shrunk [[texture(0)]], texture2d<float> blurred [[texture(1)]])
{
    float4 sharp = shrunk.sample(smoothSampler, in.uv);
    return float4(sharp.rgb, 2.0 * max(blurred.sample(smoothSampler, in.uv).a, sharp.a) - sharp.a);
}

fragment float4 focusSmallBlurFragment(ScreenInput in [[stage_in]], texture2d<float> image [[texture(0)]])
{
    float2 offset = 0.5 * texelOf(image);
    return (image.sample(smoothSampler, in.uv - offset) + image.sample(smoothSampler, in.uv + offset)
          + image.sample(smoothSampler, in.uv + offset * float2(1.0, -1.0)) + image.sample(smoothSampler, in.uv + offset * float2(-1.0, 1.0))) / 4.0;
}

fragment float4 focusFinalFragment(ScreenInput in [[stage_in]], constant FocusUniforms& focus [[buffer(0)]], texture2d<float> scene [[texture(0)]],
                                   texture2d<float> smallBlur [[texture(1)]], texture2d<float> largeBlur [[texture(2)]], texture2d<float> prepass [[texture(3)]])
{
    float2 texel = texelOf(scene);
    float3 close = (scene.sample(smoothSampler, in.uv + float2(0.5, -1.5) * texel).rgb + scene.sample(smoothSampler, in.uv + float2(-1.5, -0.5) * texel).rgb
                  + scene.sample(smoothSampler, in.uv + float2(-0.5, 1.5) * texel).rgb + scene.sample(smoothSampler, in.uv + float2(1.5, 0.5) * texel).rgb) * 4.0 / 17.0;
    float4 medium = smallBlur.sample(smoothSampler, in.uv);
    float3 large = largeBlur.sample(smoothSampler, in.uv).rgb;
    float depth = prepass.sample(pointSampler, in.uv).a;
    float blur = medium.a;
    if (depth <= kSkyDepth)
        blur = max(blur, clamp(focus.farEquation.x * depth + focus.farEquation.y, 0.0, focus.farEquation.z));
    float4 weights = saturate(blur * focus.lerpScale + focus.lerpBias);
    weights.yz = min(weights.yz, 1.0 - weights.xy);
    float amount = dot(weights.yzw, float3(16.0 / 17.0, 1.0, 1.0));
    float3 color = weights.y * close + weights.z * medium.rgb + weights.w * large;
    return float4(color + scene.sample(pointSampler, in.uv).rgb * (1.0 - amount), 1.0);
}

fragment float4 brightPassFragment(ScreenInput in [[stage_in]], constant RangeUniforms& range [[buffer(0)]], texture2d<float> scene [[texture(0)]],
                                   texture2d<float> adapted [[texture(1)]])
{
    float2 texel = texelOf(scene);
    float3 average = float3(0.0);
    for (int i = 0; i < 4; ++i)
        average += scene.sample(smoothSampler, in.uv + (float2(i & 1, i >> 1) * 2.0 - 1.0) * texel).rgb * 0.25;
    float bright = range.tone.y / (adapted.sample(pointSampler, float2(0.5)).r + 0.0001) * dot(average, kRelativeLuminance);
    return float4(bright < range.bloom.x ? float3(0.0) : average / FRAME_BRIGHTEST, 1.0);
}

fragment float4 quarterFragment(ScreenInput in [[stage_in]], texture2d<float> image [[texture(0)]])
{
    float2 texel = texelOf(image);
    float4 sum = float4(0.0);
    for (int y = 0; y < 4; ++y)
        for (int x = 0; x < 4; ++x)
            sum += image.sample(smoothSampler, in.uv + (float2(x, y) - 1.5) * texel);
    return sum / 16.0;
}

float gaussian(float x, float mean, float deviation)
{
    return exp(-(x - mean) * (x - mean) / (2.0 * deviation * deviation)) / sqrt(2.0 * M_PI_F * deviation * deviation);
}

fragment float4 bloomBlurFragment(ScreenInput in [[stage_in]], constant float4& direction [[buffer(0)]], constant RangeUniforms& range [[buffer(1)]],
                                  texture2d<float> image [[texture(0)]])
{
    float2 stride = direction.xy * texelOf(image);
    float3 sum = float3(0.0);
    for (int i = -4; i <= 4; ++i)
        sum += image.sample(smoothSampler, in.uv + stride * float(i)).rgb * range.bloom.y * gaussian(float(i) / 4.0, range.bloom.z, range.bloom.w);
    return float4(sum, 1.0);
}

fragment float4 firstLuminanceFragment(ScreenInput in [[stage_in]], constant RangeUniforms& range [[buffer(0)]], texture2d<float> scene [[texture(0)]])
{
    float2 texel = texelOf(scene);
    float sum = 0.0;
    for (int y = -1; y <= 1; ++y)
        for (int x = -1; x <= 1; ++x)
            sum += log(max(dot(scene.sample(smoothSampler, in.uv + float2(x, y) * texel).rgb, kRelativeLuminance), range.tone.z));
    return float4(exp(sum / 9.0));
}

fragment float4 adaptedLuminanceFragment(ScreenInput in [[stage_in]], constant RangeUniforms& range [[buffer(0)]], texture2d<float> current [[texture(0)]],
                                         texture2d<float> previous [[texture(1)]])
{
    float before = previous.sample(pointSampler, float2(0.5)).r;
    float now = current.sample(smoothSampler, float2(0.5)).r;
    return float4(before + (now - before) * (1.0 - exp(-range.tone.w)));
}

float3 displayColor(float3 color, texture2d<float> ramp, float inverseGamma)
{
    color = float3(ramp.sample(smoothSampler, float2(color.r, 0.5)).r, ramp.sample(smoothSampler, float2(color.g, 0.5)).g,
                   ramp.sample(smoothSampler, float2(color.b, 0.5)).b);
    return pow(abs(color), float3(inverseGamma));
}

fragment float4 combineFragment(ScreenInput in [[stage_in]], constant RangeUniforms& range [[buffer(0)]], texture2d<float> scene [[texture(0)]],
                                texture2d<float> adapted [[texture(1)]], texture2d<float> bloomMap [[texture(2)]], texture2d<float> ramp [[texture(3)]])
{
    float3 color = scene.sample(pointSampler, in.uv).rgb;
    float3 bloom = bloomMap.sample(smoothSampler, in.uv).rgb;
    float average = adapted.sample(pointSampler, float2(0.5)).r;
    if (range.shift.w > 0.0) {
        float amount = saturate((1.0 - (average + 1.5) / 4.1) * range.shift.w);
        color = mix(color, dot(color, kRodLuminance) * range.shift.rgb, amount);
        bloom = mix(bloom, dot(bloom, kRodLuminance) * range.shift.rgb, amount);
    }
    if (range.tone.x > 0.0)
        color = mix(color, color * range.tone.y / (average + 0.0001) * dot(color, kRelativeLuminance), range.tone.x);
    return float4(displayColor(color + range.output.x * bloom, ramp, range.output.y), 1.0);
}

fragment float4 gammaFragment(ScreenInput in [[stage_in]], constant RangeUniforms& range [[buffer(0)]], texture2d<float> scene [[texture(0)]],
                              texture2d<float> ramp [[texture(1)]])
{
    return float4(displayColor(scene.sample(pointSampler, in.uv).rgb, ramp, range.output.y), 1.0);
}

fragment float4 copyFragment(ScreenInput in [[stage_in]], texture2d<float> image [[texture(0)]])
{
    return float4(image.sample(smoothSampler, in.uv).rgb, 1.0);
}

fragment float4 rayOccludeFragment(ScreenInput in [[stage_in]], constant RayUniforms& rays [[buffer(0)]], texture2d<float> scene [[texture(0)]],
                                   texture2d<float> prepass [[texture(1)]])
{
    if (prepass.sample(pointSampler, in.uv).a < kSkyDepth)
        return float4(0.0, 0.0, 0.0, 1.0);
    float3 color = scene.sample(smoothSampler, in.uv).rgb;
    return float4((color + dot(color, kBrightLuminance) + 0.0001) * rays.sunAndAmount.w, 1.0);
}

fragment float4 rayFragment(ScreenInput in [[stage_in]], constant RayUniforms& rays [[buffer(0)]], texture2d<float> occluded [[texture(0)]],
                            texture2d<float> scene [[texture(1)]])
{
    float3 base = scene.sample(smoothSampler, in.uv).rgb;
    float amount = rays.sunAndAmount.z;
    int samples = int(rays.march.x * amount);
    if (samples <= 0)
        return float4(base, 1.0);
    float2 uv = in.uv;
    float2 stride = (uv - rays.sunAndAmount.xy) * rays.march.y / float(samples);
    float3 color = occluded.sample(smoothSampler, uv).rgb;
    float strength = rays.march.z;
    for (int i = 0; i < samples; ++i) {
        uv -= stride;
        color += occluded.sample(smoothSampler, uv, level(0.0)).rgb * strength;
        strength *= rays.march.w;
    }
    return float4(base + amount * color * rays.exposure.x, 1.0);
}

vertex ScreenInput pictureVertex(uint vertexId [[vertex_id]], constant float4& area [[buffer(0)]])
{
    float2 corner = float2(float(vertexId & 1), float(vertexId >> 1));
    float2 place = area.xy + corner * area.zw;
    ScreenInput result;
    result.position = float4(place.x * 2.0 - 1.0, 1.0 - place.y * 2.0, 0.0, 1.0);
    result.uv = corner;
    return result;
}

fragment float4 pictureFragment(ScreenInput in [[stage_in]], texture2d<float> image [[texture(0)]])
{
    return image.sample(smoothSampler, in.uv);
}
