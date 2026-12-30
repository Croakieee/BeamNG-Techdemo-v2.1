#include "frame.glsl"
#include "water_surface.glsl"

layout(binding = 0) uniform sampler2D rippleMap;
layout(binding = 1) uniform sampler2D refraction;
layout(binding = 3) uniform sampler2D reflection;
layout(binding = 4) uniform samplerCube environment;
layout(binding = 5) uniform sampler2D foamMap;

in WaterPoint {
    vec3 world;
    vec3 slopeX;
    vec3 slopeY;
    float depth;
} surface;

out vec4 result;

vec2 rippleCoordinates(vec2 point, float time, vec4 ripple, vec4 motion)
{
    vec2 uv = point * ripple.zw + ripple.xy * time * motion.x;
    return vec2(motion.y * uv.x - motion.z * uv.y, motion.z * uv.x + motion.y * uv.y);
}

void main()
{
    float time = frame.eyeAndTime.w;
    vec3 bump = vec3(0.0);
    for (int i = 0; i < 3; ++i) {
        vec4 texel = texture(rippleMap, rippleCoordinates(surface.world.xy, time, water.ripples[i], water.rippleMotions[i]));
        bump += (texel.rgb * 2.0 - 1.0) * water.rippleMotions[i].w;
    }
    bump = mix(vec3(0.0, 0.0, 1.0), normalize(bump), water.surface.w);
    vec3 normal = bump.x * surface.slopeX + bump.y * surface.slopeY + bump.z * cross(surface.slopeX, surface.slopeY);

    vec2 screen = gl_FragCoord.xy * frame.screen.xy;
    bool ready = water.options.x > 0.0;
    float straight = ready ? max(viewDepth(screen) - surface.depth, 0.0) : water.size.z;
    float reach = saturate((surface.depth - water.distortion.x) / water.distortion.y);
    float distortion = reach * saturate(straight / water.distortion.z);
    vec2 bent = screen + normal.xy * distortion / surface.depth;
    float deep = straight;
    if (ready) {
        deep = viewDepth(bent) - surface.depth;
        if (deep < straight && deep >= 0.0) {
            distortion = reach * saturate(deep / water.distortion.z);
            bent = screen + normal.xy * distortion / surface.depth;
            deep = viewDepth(bent) - surface.depth;
        }
        if (deep < 0.1) {
            bent = screen;
            deep = straight;
            distortion = 0.0;
        }
    }
    vec3 below = ready ? textureLod(refraction, bent, 0.0).rgb : vec3(0.0);
    vec3 ambient = water.options.y > 0.0 ? vec3(1.0) : frame.ambientColor.rgb;
    vec3 view = normalize(surface.world - frame.eyeAndTime.xyz);
    float facing = saturate(dot(-view, normal));
    vec3 sky = texture(environment, reflect(view, normal)).rgb * frame.ambientColor.a;
    vec2 shift = normal.xy * water.foam.w;
    vec4 foam = vec4(0.0);
    for (int i = 0; i < 2; ++i) {
        vec4 layer = water.foamLayers[i];
        foam += texture(foamMap, surface.world.xy * layer.zw + layer.xy * time + shift);
    }
    if (frame.eyeAndTime.z < surface.world.z) {
        result = vec4(below, 1.0);
        return;
    }
    vec3 mirrored = water.options.z > 0.0 ? textureLod(reflection, screen + normal.xy * distortion / surface.depth, 0.0).rgb : sky;
    mirrored = mix(mirrored, sky, facing);

    below *= 1.0 - saturate(deep / water.fog.z) * water.fog.w;
    float murk = 1.0 - saturate(exp(-water.fog.x * max(deep - water.fog.y, 0.0)));
    vec3 base = water.color.rgb * textureLod(gradient, vec2(saturate(deep / water.options.w), 0.5), 0.0).rgb * ambient;
    float fresnel = water.fresnel.x + (1.0 - water.fresnel.x) * pow(1.0 - facing, water.fresnel.y);
    fresnel *= murk * saturate(surface.depth - 0.1) * water.fresnel.z;
    vec3 color = mix(mix(below, base, murk), mirrored, fresnel);

    float shine = pow(saturate(dot(normal, normalize(frame.sunDirection.xyz - view))), water.specular.w) * saturate(deep * 0.5);
    color += water.specular.rgb * (water.options.y > 0.0 ? vec3(1.0) : frame.sunColor.rgb) * shine;

    foam = saturate(foam);
    foam.rgb = mix(foam.rgb, ambient, water.foam.z);
    float shallow = saturate(deep / water.foam.y);
    float cover = 1.0 - shallow * shallow;
    if (cover > 0.8)
        cover -= cover * (cover - 0.8) / 0.2;
    cover *= water.foam.x * foam.a;
    color += foam.rgb * water.foam.x * cover * foam.a;
    result = vec4(toDisplay(applyFog(color, surface.world)), 1.0);
}
