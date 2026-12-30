#include "frame.glsl"
#include "prepass.glsl"

in Ground {
    vec3 world;
    vec3 normal;
    vec2 cell;
} ground;

out vec4 result;

void main()
{
    result = prepassValue(ground.world, ground.normal);
}
