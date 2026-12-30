#include "frame.glsl"

layout(std430, binding = 0) readonly buffer Blades { vec4 blades[]; };
layout(std140, binding = 4) uniform FadeBlock { vec4 fade; };

out Blade {
    vec3 world;
    vec2 uv;
    float fade;
} result;

const vec2 kCorners[6] = vec2[6](vec2(0, 0), vec2(1, 0), vec2(0, 1), vec2(0, 1), vec2(1, 0), vec2(1, 1));

void main()
{
    vec2 corner = kCorners[gl_VertexID];
    vec4 blade = blades[gl_InstanceID];
    float sway = sin(frame.eyeAndTime.w * 1.7 + blade.x + blade.y) * 0.06 * blade.w * corner.y;
    result.world = blade.xyz + (frame.cameraRight.xyz * (corner.x - 0.5) + vec3(0.0, 0.0, 1.0) * corner.y) * blade.w + vec3(sway, sway * 0.5, 0.0);
    result.uv = vec2(corner.x, 1.0 - corner.y);
    result.fade = 1.0 - saturate((distance(frame.eyeAndTime.xyz, blade.xyz) - fade.x) / max(fade.y - fade.x, 0.01));
    gl_Position = result.fade <= 0.0 ? vec4(0.0, 0.0, -1.0, 1.0) : frame.viewProjection * vec4(result.world, 1.0);
}
