#include "frame.glsl"

layout(location = 0) in vec3 position;
layout(location = 1) in vec3 normal;
layout(location = 2) in vec4 tangentAndHandedness;
layout(location = 3) in vec2 uv;

layout(std430, binding = 0) readonly buffer Instances { mat4 transforms[]; };

out Surface {
    vec3 world;
    vec3 normal;
    vec3 tangent;
    vec3 bitangent;
    vec2 uv;
} result;

void main()
{
    mat4 transform = transforms[gl_InstanceID];
    mat3 basis = mat3(transform);
    mat3 normalBasis = mat3(cross(basis[1], basis[2]), cross(basis[2], basis[0]), cross(basis[0], basis[1]));
    vec4 world = transform * vec4(position, 1.0);
    gl_Position = frame.viewProjection * world;
    result.world = world.xyz;
    result.normal = normalBasis * normal;
    result.tangent = basis * tangentAndHandedness.xyz;
    result.bitangent = cross(result.normal, result.tangent) * tangentAndHandedness.w;
    result.uv = uv;
}
