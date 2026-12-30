#include "screen.glsl"

layout(binding = 0) uniform sampler2D image;

void main()
{
    vec2 offset = 0.5 * texelOf(image);
    result = (texture(image, uv - offset) + texture(image, uv + offset)
            + texture(image, uv + offset * vec2(1.0, -1.0)) + texture(image, uv + offset * vec2(-1.0, 1.0))) / 4.0;
}
