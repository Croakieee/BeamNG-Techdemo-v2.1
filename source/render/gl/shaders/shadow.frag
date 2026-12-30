layout(std140, binding = 1) uniform MaterialBlock { MaterialUniforms material; };
layout(binding = 0) uniform sampler2D diffuseMap;

in vec2 surfaceUv;

void main()
{
    if (material.alphaTest != 0 && texture(diffuseMap, surfaceUv).a < max(material.alphaReference, 0.3))
        discard;
}
