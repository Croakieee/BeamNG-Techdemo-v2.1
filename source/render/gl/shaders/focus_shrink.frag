#include "screen.glsl"

layout(std140, binding = 4) uniform Settings { FocusUniforms focus; };
layout(binding = 0) uniform sampler2D scene;
layout(binding = 1) uniform sampler2D prepass;

void main()
{
    vec2 texel = texelOf(scene);
    vec3 color = vec3(0.0);
    float blur = 0.0;
    for (int row = 0; row < 4; ++row) {
        for (int column = 0; column < 4; ++column) {
            vec2 place = uv + (vec2(column, row) - 1.5) * texel;
            color += texture(scene, place).rgb / 16.0;
            float depth = texture(prepass, place).a;
            blur = max(blur, clamp(focus.nearEquation.x * depth + focus.nearEquation.y, 0.0, focus.nearEquation.z));
        }
    }
    result = vec4(color, blur);
}
