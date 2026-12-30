#include "screen.glsl"

layout(std140, binding = 4) uniform Settings { vec4 settings; };
layout(binding = 0) uniform sampler2D occlusion;
layout(binding = 1) uniform sampler2D prepass;

void main()
{
    vec4 center = textureLod(prepass, uv, 0.0);
    vec2 stride = settings.xy * texelOf(occlusion);
    float sum = texture(occlusion, uv).r * 0.5;
    float total = 0.5;
    for (int side = -1; side <= 1; side += 2) {
        for (int i = 0; i < 4; ++i) {
            vec2 place = uv + stride * (3.5 - float(i)) * float(side);
            vec4 tap = textureLod(prepass, place, 0.0);
            if (abs(tap.a - center.a) >= settings.z || dot(tap.xyz, center.xyz) <= settings.w)
                continue;
            sum += textureLod(occlusion, place, 0.0).r * kBlurKernel[i];
            total += kBlurKernel[i];
        }
    }
    result = vec4(sum / total);
}
