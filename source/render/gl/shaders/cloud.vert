#include "frame.glsl"

out CloudLayer {
    vec2 uv0;
    vec2 uv1;
    vec2 uv2;
    vec3 local;
} result;

const int kCells = 48;
const ivec2 kCorners[6] = ivec2[6](ivec2(0, 0), ivec2(1, 0), ivec2(0, 1), ivec2(0, 1), ivec2(1, 0), ivec2(1, 1));

void main()
{
    int quad = gl_VertexID / 6;
    vec2 uv = vec2(ivec2(quad % kCells, quad / kCells) + kCorners[gl_VertexID % 6]) / float(kCells);
    vec2 plane = uv * 2.0 - 1.0;
    float height = (cos(length(plane)) - cos(1.0) - 0.01) * frame.cloudScale12HeightCoverage.z;
    result.local = vec3(plane, height);
    gl_Position = frame.viewProjection * vec4(frame.eyeAndTime.xyz + result.local * 100.0, 1.0);
    gl_Position.z = gl_Position.w;
    uv += 0.5;
    result.uv0 = uv * frame.cloudOffset2AndScale0.z + frame.cloudOffsets01.xy;
    result.uv1 = uv * frame.cloudScale12HeightCoverage.x + frame.cloudOffsets01.zw;
    result.uv2 = uv * frame.cloudScale12HeightCoverage.y + frame.cloudOffset2AndScale0.xy;
}
