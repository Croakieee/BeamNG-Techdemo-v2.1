#include "screen.glsl"

layout(binding = 0) uniform sampler2D shrunk;
layout(binding = 1) uniform sampler2D blurred;

void main()
{
    vec4 sharp = texture(shrunk, uv);
    result = vec4(sharp.rgb, 2.0 * max(texture(blurred, uv).a, sharp.a) - sharp.a);
}
