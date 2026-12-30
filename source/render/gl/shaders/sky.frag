#include "frame.glsl"

in vec2 clip;

out vec4 result;

float vernierScale(float cosine)
{
    float x = 1.0 - cosine;
    return 0.25 * exp(-0.00287 + x * (0.459 + x * (3.83 + x * (-6.80 + x * 5.25))));
}

void main()
{
    vec4 target = frame.inverseViewProjection * vec4(clip, 0.5, 1.0);
    vec3 direction = normalize(target.xyz / target.w - frame.eyeAndTime.xyz);
    vec3 upward = normalize(vec3(direction.xy, max(direction.z, 0.0)));
    vec3 light = frame.sunDirection.xyz;
    vec3 start = vec3(0.0, 0.0, 1.0);
    vec3 ray = upward * (200000.0 / 6378000.0);
    float span = length(ray);
    ray /= span;
    float scale = frame.skyWavelengths.w;
    float scaleOverDepth = scale / 0.25;
    float startOffset = vernierScale(ray.z);
    vec3 stride = ray * span * 0.5;
    vec3 point = start + stride * 0.5;
    vec3 front = vec3(0.0);
    for (int i = 0; i < 2; ++i) {
        float height = length(point);
        float depth = exp(scaleOverDepth * (1.0 - height));
        float scatter = startOffset + depth * (vernierScale(dot(light, point) / height) - vernierScale(dot(ray, point) / height));
        front += exp(-scatter * (frame.skyWavelengths.xyz * frame.skyScattering.y + frame.skyScattering.w)) * depth * span * 0.5 * scale;
        point += stride;
    }
    vec3 rayleigh = front * frame.skyWavelengths.xyz * frame.skyScattering.x;
    if (frame.skyColorize.a > 0.0)
        rayleigh = luminance(rayleigh) * frame.skyColorize.a * frame.skyColorize.rgb;
    vec3 mie = front * frame.skyScattering.z;
    float cosine = -dot(light, upward);
    const float g = -0.991;
    float phase = 1.5 * ((1.0 - g * g) / (2.0 + g * g)) * (1.0 + cosine * cosine) / pow(abs(1.0 + g * g - 2.0 * g * cosine), 1.5);
    result = vec4(toDisplay(rayleigh + phase * mie), 1.0);
}
