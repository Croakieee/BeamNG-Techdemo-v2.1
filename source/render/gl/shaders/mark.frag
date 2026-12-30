layout(binding = 0) uniform sampler2D image;

in vec4 color;
in vec2 uv;

out vec4 result;

void main()
{
    result = texture(image, uv) * color;
}
