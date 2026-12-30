#include "screen.glsl"

layout(std140, binding = 4) uniform Settings { RangeUniforms range; };
layout(binding = 0) uniform sampler2D scene;

void main()
{
    vec2 texel = texelOf(scene);
    float sum = 0.0;
    for (int y = -1; y <= 1; ++y)
        for (int x = -1; x <= 1; ++x)
            sum += log(max(dot(texture(scene, uv + vec2(x, y) * texel).rgb, kRelativeLuminance), range.tone.z));
    result = vec4(exp(sum / 9.0));
}
