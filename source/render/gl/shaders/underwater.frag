#include "frame.glsl"
#include "water_surface.glsl"

in vec2 clip;

out vec4 result;

void main()
{
    vec2 uv = vec2(clip.x, -clip.y) * 0.5 + 0.5;
    vec4 target = frame.inverseViewProjection * vec4(clip, 1.0, 1.0);
    vec3 ray = normalize(target.xyz / target.w - frame.eyeAndTime.xyz);
    float range = viewDepth(uv) / max(dot(ray, frame.cameraForward.xyz), 0.01);
    float room = water.surface.z - frame.eyeAndTime.z;
    if (ray.z > 0.0)
        range = min(range, room / max(ray.z, 0.0001));
    float murk = 1.0 - saturate(exp(-water.fog.x * max(range - water.fog.y, 0.0)));
    float wet = 1.0 - saturate((room - ray.z * range) / water.fog.z) * water.fog.w;
    vec3 color = water.underwater.rgb * textureLod(gradient, vec2(saturate(range / water.options.w), 0.5), 0.0).rgb * frame.ambientColor.rgb;
    float cover = 1.0 - wet * (1.0 - murk);
    result = vec4(toDisplay(color * murk / max(cover, 0.0001)), cover);
}
