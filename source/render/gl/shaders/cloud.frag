#include "frame.glsl"

layout(binding = 0) uniform sampler2D clouds;

in CloudLayer {
    vec2 uv0;
    vec2 uv1;
    vec2 uv2;
    vec3 local;
} layer;

out vec4 result;

void main()
{
    float coverage = frame.cloudScale12HeightCoverage.w;
    vec4 base = texture(clouds, layer.uv0);
    vec4 noise1 = normalize((texture(clouds, layer.uv1) - 0.5) * 2.0);
    vec4 noise2 = normalize((texture(clouds, layer.uv2) - 0.5) * 2.0);
    vec3 noise = normalize(noise1 + noise2).xyz;
    float noiseHeight = noise1.a * noise2.a * (coverage * 0.5 + 0.5);
    vec3 normal = normalize(normalize(base.xyz * 2.0 - 1.0) + noise);
    vec3 light = frame.sunDirection.xyz;
    vec3 view = normalize(vec3(-layer.local.xy, layer.local.z));
    float incidence = dot(normal, vec3(-light.xy, light.z));
    float wrapped = saturate(incidence * 0.5 + 0.5);
    float term = saturate(wrapped + (1.0 - incidence) * incidence) * 0.5;
    float angle = dot(light, view);
    term *= 0.75 * (1.0 + angle * angle);
    vec3 color = frame.cloudColorAndExposure.rgb * mix(frame.ambientColor.rgb, frame.sunColor.rgb, term) * frame.cloudColorAndExposure.w;
    float bias = (coverage - 0.5) * 2.0;
    float alpha = (base.a + bias + noiseHeight) / (1.0 + bias);
    alpha = saturate(alpha * pow(saturate(coverage), 0.25));
    float rise = saturate(pow(max(layer.local.z, 0.0), 2.0));
    result = vec4(toDisplay(color), alpha * rise * rise);
}
