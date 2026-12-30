#include "screen.glsl"

layout(std140, binding = 4) uniform Settings { vec4 direction; };
layout(binding = 0) uniform sampler2D image;

void main()
{
    vec2 stride = direction.xy * texelOf(image);
    result = vec4(0.0);
    for (int side = -1; side <= 1; side += 2)
        for (int i = 0; i < 4; ++i)
            result += texture(image, uv + stride * (3.5 - float(i)) * float(side)) * kBlurKernel[i] * 0.5 / 1.3;
}
