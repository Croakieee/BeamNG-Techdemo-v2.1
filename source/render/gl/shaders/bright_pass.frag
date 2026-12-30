#include "screen.glsl"

layout(std140, binding = 4) uniform Settings { RangeUniforms range; };
layout(binding = 0) uniform sampler2D scene;
layout(binding = 1) uniform sampler2D adapted;

void main()
{
    vec2 texel = texelOf(scene);
    vec3 average = vec3(0.0);
    for (int i = 0; i < 4; ++i)
        average += texture(scene, uv + (vec2(i & 1, i >> 1) * 2.0 - 1.0) * texel).rgb * 0.25;
    float bright = range.tone.y / (texture(adapted, vec2(0.5)).r + 0.0001) * dot(average, kRelativeLuminance);
    result = vec4(bright < range.bloom.x ? vec3(0.0) : average / FRAME_BRIGHTEST, 1.0);
}
