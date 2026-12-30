layout(std140, binding = 3) uniform WaterBlock { WaterUniforms water; };
layout(binding = 2) uniform sampler2D depths;
layout(binding = 6) uniform sampler2D gradient;

float viewDepth(vec2 uv)
{
    float nearClip = frame.screen.z;
    float farClip = frame.screen.w;
    float depth = textureLod(depths, uv, 0.0).r;
    return nearClip * farClip / (farClip - depth * (farClip - nearClip));
}
