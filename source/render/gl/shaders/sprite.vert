#include "frame.glsl"

layout(std430, binding = 0) readonly buffer Sprites { SpriteUniforms sprites[]; };

out Sprite {
    vec2 uv;
    float depth;
    float softness;
    vec4 color;
} result;

const vec2 kCorners[6] = vec2[6](vec2(0, 0), vec2(1, 0), vec2(0, 1), vec2(0, 1), vec2(1, 0), vec2(1, 1));

void main()
{
    SpriteUniforms sprite = sprites[gl_InstanceID];
    vec2 corner = kCorners[gl_VertexID];
    vec2 local = corner - 0.5;
    vec2 turned = vec2(local.x * sprite.rotation.x - local.y * sprite.rotation.y, local.x * sprite.rotation.y + local.y * sprite.rotation.x);
    vec3 world = sprite.positionAndSize.xyz + (frame.cameraRight.xyz * turned.x + frame.cameraUp.xyz * turned.y) * sprite.positionAndSize.w;
    gl_Position = frame.viewProjection * vec4(world, 1.0);
    result.uv = vec2(corner.x, 1.0 - corner.y);
    result.color = sprite.color;
    result.depth = gl_Position.w;
    result.softness = sprite.rotation.z;
}
