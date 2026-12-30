out vec2 clip;

void main()
{
    clip = vec2(float((gl_VertexID << 1) & 2), float(gl_VertexID & 2)) * 2.0 - 1.0;
    gl_Position = vec4(clip, 1.0, 1.0);
}
