layout(std140, binding = 4) uniform ShadowBlock { mat4 projection; };
layout(std430, binding = 0) readonly buffer Instances { mat4 transforms[]; };

layout(location = 0) in vec3 position;
layout(location = 3) in vec2 uv;

out vec2 surfaceUv;

void main()
{
    gl_Position = projection * transforms[gl_InstanceID] * vec4(position, 1.0);
    surfaceUv = uv;
}
