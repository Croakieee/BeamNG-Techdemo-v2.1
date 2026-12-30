#include "screen.glsl"

layout(std140, binding = 4) uniform Settings { RayUniforms rays; };
layout(binding = 0) uniform sampler2D occluded;
layout(binding = 1) uniform sampler2D scene;

void main()
{
    vec3 base = textureLod(scene, uv, 0.0).rgb;
    float amount = rays.sunAndAmount.z;
    int samples = int(rays.march.x * amount);
    if (samples <= 0) {
        result = vec4(base, 1.0);
        return;
    }
    vec2 place = uv;
    vec2 stride = (uv - rays.sunAndAmount.xy) * rays.march.y / float(samples);
    vec3 color = textureLod(occluded, place, 0.0).rgb;
    float strength = rays.march.z;
    for (int i = 0; i < samples; ++i) {
        place -= stride;
        color += textureLod(occluded, place, 0.0).rgb * strength;
        strength *= rays.march.w;
    }
    result = vec4(base + amount * color * rays.exposure.x, 1.0);
}
