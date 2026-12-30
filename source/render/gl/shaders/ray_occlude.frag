#include "screen.glsl"

layout(std140, binding = 4) uniform Settings { RayUniforms rays; };
layout(binding = 0) uniform sampler2D scene;
layout(binding = 1) uniform sampler2D prepass;

const vec3 kBrightLuminance = vec3(0.3125, 0.6154, 0.0721);

void main()
{
    vec3 color = texture(scene, uv).rgb;
    result = texture(prepass, uv).a < kSkyDepth ? vec4(0.0, 0.0, 0.0, 1.0) : vec4((color + dot(color, kBrightLuminance) + 0.0001) * rays.sunAndAmount.w, 1.0);
}
