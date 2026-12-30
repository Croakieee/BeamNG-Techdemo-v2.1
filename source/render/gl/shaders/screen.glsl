in vec2 uv;

out vec4 result;

const float kSkyDepth = 0.999;
const vec3 kRelativeLuminance = vec3(0.2126, 0.7152, 0.0722);
const vec4 kBlurKernel = vec4(0.175, 0.275, 0.375, 0.475);

float saturate(float value) { return clamp(value, 0.0, 1.0); }
vec4 saturate(vec4 value) { return clamp(value, 0.0, 1.0); }

vec2 texelOf(sampler2D image)
{
    return 1.0 / vec2(textureSize(image, 0));
}
