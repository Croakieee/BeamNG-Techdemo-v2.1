#include "frame.glsl"
#include "lighting.glsl"

layout(binding = 0) uniform sampler2D diffuseMap;

in Blade {
    vec3 world;
    vec2 uv;
    float fade;
} blade;

out vec4 result;

void main()
{
    vec4 texel = texture(diffuseMap, blade.uv);
    if (texel.a * blade.fade < 0.4)
        discard;
    Lighting lighting = computeLighting(blade.world, vec3(0.0, 0.0, 1.0), vec3(0.0, 0.0, 1.0), 16.0, 1.0);
    result = vec4(toDisplay(applyFog(texel.rgb * lighting.diffuse, blade.world)), 1.0);
}
