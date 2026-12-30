layout(std140, binding = 0) uniform FrameBlock { FrameUniforms frame; };

float saturate(float value) { return clamp(value, 0.0, 1.0); }
vec2 saturate(vec2 value) { return clamp(value, 0.0, 1.0); }
vec3 saturate(vec3 value) { return clamp(value, 0.0, 1.0); }
vec4 saturate(vec4 value) { return clamp(value, 0.0, 1.0); }

float luminance(vec3 color)
{
    return dot(color, vec3(0.30, 0.59, 0.11));
}

vec3 toDisplay(vec3 color)
{
    return (frame.options & FRAME_HIGH_RANGE) != 0u ? clamp(color, 0.0, FRAME_BRIGHTEST) : saturate(color);
}

vec3 applyFog(vec3 color, vec3 world)
{
    float range = length(world - frame.eyeAndTime.xyz) - frame.fogParameters.y;
    float height = saturate(1.0 - world.z * frame.fogParameters.z);
    float clear = exp(-frame.fogParameters.x * max(range, 0.0) * height);
    return mix(frame.fogColor.rgb, color, saturate(clear));
}
