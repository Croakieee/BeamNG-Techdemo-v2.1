#include "screen.glsl"

layout(binding = 0) uniform sampler2D image;

void main()
{
    result = texture(image, uv);
}
