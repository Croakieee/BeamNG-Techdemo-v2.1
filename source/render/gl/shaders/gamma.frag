#include "screen.glsl"
#include "display_color.glsl"

layout(std140, binding = 4) uniform Settings { RangeUniforms range; };
layout(binding = 0) uniform sampler2D scene;
layout(binding = 1) uniform sampler2D ramp;

void main()
{
    result = vec4(displayColor(texture(scene, uv).rgb, ramp, range.output_.y), 1.0);
}
