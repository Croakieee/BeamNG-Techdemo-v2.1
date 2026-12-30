#include "frame.glsl"
#include "prepass.glsl"

layout(std140, binding = 1) uniform MaterialBlock { MaterialUniforms material; };
layout(binding = 0) uniform sampler2D diffuseMap;

in Surface {
    vec3 world;
    vec3 normal;
    vec3 tangent;
    vec3 bitangent;
    vec2 uv;
} surface;

out vec4 result;

void main()
{
    if (material.alphaTest != 0 && material.layerCount == 1 && texture(diffuseMap, surface.uv).a < max(material.alphaReference, 0.004))
        discard;
    result = prepassValue(surface.world, surface.normal);
}
