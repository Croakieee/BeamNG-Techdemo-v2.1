#include "screen.glsl"

layout(std140, binding = 4) uniform Settings { OcclusionUniforms settings; };
layout(binding = 0) uniform sampler2D prepass;
layout(binding = 1) uniform sampler2D noise;

const vec3 kOcclusionDirections[32] = vec3[32](
    vec3(0.295184, 0.077723, 0.068429), vec3(-0.271976, -0.365221, -0.838363), vec3(0.547713, 0.467576, 0.488515),
    vec3(0.662808, -0.031733, -0.584758), vec3(-0.025717, 0.218955, -0.657094), vec3(-0.310153, -0.365223, -0.370701),
    vec3(-0.101407, -0.006313, -0.747665), vec3(-0.769138, 0.360399, -0.086847), vec3(-0.271988, -0.275140, -0.905353),
    vec3(0.096740, -0.566901, 0.700151), vec3(0.562872, -0.735136, -0.094647), vec3(0.379877, 0.359278, 0.190061),
    vec3(0.519064, -0.023055, 0.405068), vec3(-0.301036, 0.114696, -0.088885), vec3(-0.282922, 0.598305, 0.487214),
    vec3(-0.181859, 0.251670, -0.679702), vec3(-0.191463, -0.635818, -0.512919), vec3(-0.293655, 0.427423, 0.078921),
    vec3(-0.267983, 0.680534, -0.132880), vec3(0.139611, 0.319637, 0.477439), vec3(-0.352086, 0.311040, 0.653913),
    vec3(0.321032, 0.805279, 0.487345), vec3(0.073516, 0.820734, -0.414183), vec3(-0.155324, 0.589983, -0.411460),
    vec3(0.335976, 0.170782, -0.527627), vec3(0.463460, -0.355658, -0.167689), vec3(0.222654, 0.596550, -0.769406),
    vec3(0.922138, -0.042070, 0.147555), vec3(-0.727050, -0.329192, 0.369826), vec3(-0.090731, 0.533820, 0.463767),
    vec3(-0.323457, -0.876559, -0.238524), vec3(-0.663277, -0.372384, -0.342856)
);

float ringOcclusion(vec3 origin, vec3 normal, vec3 mirror, vec4 ring, int first, int last)
{
    float farClip = settings.projection.z;
    vec3 radius = vec3(ring.x / (origin.z * farClip) * settings.projection.xy, ring.x / farClip);
    float minimum = radius.z * ring.z;
    float maximum = radius.z * ring.w;
    float total = 0.0;
    for (int i = first; i < last; ++i) {
        vec3 direction = reflect(kOcclusionDirections[i], mirror);
        direction *= sign(dot(direction, normal));
        vec3 point = origin + radius * vec3(direction.x, -direction.z, direction.y);
        vec4 occluder = textureLod(prepass, point.xy, 0.0);
        float difference = point.z - occluder.a;
        if (difference < 0.0 || difference < minimum || difference > maximum)
            continue;
        float facing = dot(occluder.xyz, direction);
        float weight = facing > 0.0 ? dot(occluder.xyz, normal) * facing : 1.0;
        weight *= 1.0 - (facing * 0.5 + 0.5);
        total += (1.0 - pow(saturate(difference / maximum), 0.1)) * weight;
    }
    return ring.y * total / float(last - first);
}

void main()
{
    vec4 center = textureLod(prepass, uv, 0.0);
    if (center.a >= kSkyDepth) {
        result = vec4(0.0);
        return;
    }
    vec3 mirror = normalize(textureLod(noise, gl_FragCoord.xy * texelOf(noise), 0.0).xyz * 2.0 - 1.0);
    int nearCount = int(settings.counts.x);
    int totalCount = int(settings.counts.y);
    vec3 origin = vec3(uv, center.a);
    float close = ringOcclusion(origin, center.xyz, mirror, settings.nearRing, 0, nearCount);
    float wide = ringOcclusion(origin, center.xyz, mirror, settings.farRing, nearCount, totalCount);
    result = vec4(saturate(max(close, wide) * settings.projection.w));
}
