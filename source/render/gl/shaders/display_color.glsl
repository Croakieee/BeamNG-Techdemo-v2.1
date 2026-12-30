vec3 displayColor(vec3 color, sampler2D ramp, float inverseGamma)
{
    color = vec3(texture(ramp, vec2(color.r, 0.5)).r, texture(ramp, vec2(color.g, 0.5)).g, texture(ramp, vec2(color.b, 0.5)).b);
    return pow(abs(color), vec3(inverseGamma));
}
