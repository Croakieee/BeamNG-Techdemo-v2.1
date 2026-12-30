#include "screen.glsl"

layout(std140, binding = 4) uniform Settings { RangeUniforms range; };
layout(binding = 0) uniform sampler2D current;
layout(binding = 1) uniform sampler2D previous;

void main()
{
    float before = texture(previous, vec2(0.5)).r;
    float now = texture(current, vec2(0.5)).r;
    result = vec4(before + (now - before) * (1.0 - exp(-range.tone.w)));
}
