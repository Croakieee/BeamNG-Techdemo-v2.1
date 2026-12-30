#include "screen.glsl"

layout(binding = 0) uniform sampler2D image;

void main()
{
    vec2 texel = texelOf(image);
    result = vec4(0.0);
    for (int y = 0; y < 4; ++y)
        for (int x = 0; x < 4; ++x)
            result += texture(image, uv + (vec2(x, y) - 1.5) * texel) / 16.0;
}
