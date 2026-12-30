#include "screen.glsl"

layout(std140, binding = 4) uniform Settings { vec4 direction; };
layout(std140, binding = 5) uniform Range { RangeUniforms range; };
layout(binding = 0) uniform sampler2D image;

const float kPi = 3.14159265;

float gaussian(float x, float mean, float deviation)
{
    return exp(-(x - mean) * (x - mean) / (2.0 * deviation * deviation)) / sqrt(2.0 * kPi * deviation * deviation);
}

void main()
{
    vec2 stride = direction.xy * texelOf(image);
    vec3 sum = vec3(0.0);
    for (int i = -4; i <= 4; ++i)
        sum += texture(image, uv + stride * float(i)).rgb * range.bloom.y * gaussian(float(i) / 4.0, range.bloom.z, range.bloom.w);
    result = vec4(sum, 1.0);
}
