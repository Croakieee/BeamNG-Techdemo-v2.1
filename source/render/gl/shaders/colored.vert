#include "frame.glsl"

layout(std430, binding = 0) readonly buffer Vertices { ColoredVertex vertices[]; };

out vec4 color;
out vec2 uv;

void main()
{
    gl_Position = frame.viewProjection * vertices[gl_VertexID].position;
    color = vertices[gl_VertexID].color;
    uv = vertices[gl_VertexID].coordinates.xy;
}
