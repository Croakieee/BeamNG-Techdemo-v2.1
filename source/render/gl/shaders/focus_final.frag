#include "screen.glsl"

layout(std140, binding = 4) uniform Settings { FocusUniforms focus; };
layout(binding = 0) uniform sampler2D scene;
layout(binding = 1) uniform sampler2D smallBlur;
layout(binding = 2) uniform sampler2D largeBlur;
layout(binding = 3) uniform sampler2D prepass;

void main()
{
    vec2 texel = texelOf(scene);
    vec3 close = (texture(scene, uv + vec2(0.5, -1.5) * texel).rgb + texture(scene, uv + vec2(-1.5, -0.5) * texel).rgb
                + texture(scene, uv + vec2(-0.5, 1.5) * texel).rgb + texture(scene, uv + vec2(1.5, 0.5) * texel).rgb) * 4.0 / 17.0;
    vec4 medium = texture(smallBlur, uv);
    vec3 large = texture(largeBlur, uv).rgb;
    float depth = texture(prepass, uv).a;
    float blur = medium.a;
    if (depth <= kSkyDepth)
        blur = max(blur, clamp(focus.farEquation.x * depth + focus.farEquation.y, 0.0, focus.farEquation.z));
    vec4 weights = saturate(blur * focus.lerpScale + focus.lerpBias);
    weights.yz = min(weights.yz, 1.0 - weights.xy);
    float amount = dot(weights.yzw, vec3(16.0 / 17.0, 1.0, 1.0));
    vec3 color = weights.y * close + weights.z * medium.rgb + weights.w * large;
    result = vec4(color + texture(scene, uv).rgb * (1.0 - amount), 1.0);
}
