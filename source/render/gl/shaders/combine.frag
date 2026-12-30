#include "screen.glsl"
#include "display_color.glsl"

layout(std140, binding = 4) uniform Settings { RangeUniforms range; };
layout(binding = 0) uniform sampler2D scene;
layout(binding = 1) uniform sampler2D adapted;
layout(binding = 2) uniform sampler2D bloomMap;
layout(binding = 3) uniform sampler2D ramp;

const vec3 kRodLuminance = vec3(0.2125, 0.7154, 0.0721);

void main()
{
    vec3 color = texture(scene, uv).rgb;
    vec3 bloom = texture(bloomMap, uv).rgb;
    float average = texture(adapted, vec2(0.5)).r;
    if (range.shift.w > 0.0) {
        float amount = saturate((1.0 - (average + 1.5) / 4.1) * range.shift.w);
        color = mix(color, dot(color, kRodLuminance) * range.shift.rgb, amount);
        bloom = mix(bloom, dot(bloom, kRodLuminance) * range.shift.rgb, amount);
    }
    if (range.tone.x > 0.0)
        color = mix(color, color * range.tone.y / (average + 0.0001) * dot(color, kRelativeLuminance), range.tone.x);
    result = vec4(displayColor(color + range.output_.x * bloom, ramp, range.output_.y), 1.0);
}
