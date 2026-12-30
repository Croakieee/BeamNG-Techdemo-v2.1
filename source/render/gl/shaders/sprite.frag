#include "frame.glsl"

layout(binding = 0) uniform sampler2D image;
layout(binding = 1) uniform sampler2D prepass;

in Sprite {
    vec2 uv;
    float depth;
    float softness;
    vec4 color;
} sprite;

out vec4 result;

void main()
{
    result = texture(image, sprite.uv) * sprite.color;
    if ((frame.options & FRAME_PREPASS) != 0u && sprite.softness > 0.0) {
        float behind = texture(prepass, gl_FragCoord.xy * frame.screen.xy).a * frame.screen.w;
        result.a *= saturate((behind - sprite.depth) / sprite.softness);
    }
}
