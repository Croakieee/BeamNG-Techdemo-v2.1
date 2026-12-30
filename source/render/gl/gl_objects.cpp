#include "render/gl/gl_objects.h"

#include <array>

namespace beamng::gl {

GLuint Texture::create(GLenum target)
{
    GLuint id = 0;
    glCreateTextures(target, 1, &id);
    return id;
}

Texture::Texture(GLenum target, GLenum format, int width, int height, int levels, int layers, int samples)
    : id(create(target)), format(format), width(width), height(height), levels(levels)
{
    if (target == GL_TEXTURE_2D_MULTISAMPLE)
        glTextureStorage2DMultisample(id, samples, format, width, height, GL_TRUE);
    else if (target == GL_TEXTURE_2D_ARRAY)
        glTextureStorage3D(id, levels, format, width, height, layers);
    else
        glTextureStorage2D(id, levels, format, width, height);
}

Texture::~Texture()
{
    glDeleteTextures(1, &id);
}

TexturePointer colorTarget(GLenum format, int width, int height)
{
    return std::make_shared<Texture>(GL_TEXTURE_2D, format, width, height);
}

Buffer::Buffer(const void* data, std::size_t size, GLbitfield flags)
{
    if (size == 0)
        return;
    glCreateBuffers(1, &id_);
    glNamedBufferStorage(id_, static_cast<GLsizeiptr>(size), data, flags);
}

Buffer::~Buffer()
{
    if (id_ != 0)
        glDeleteBuffers(1, &id_);
}

GLuint Framebuffer::create()
{
    GLuint id = 0;
    glCreateFramebuffers(1, &id);
    return id;
}

Framebuffer::Framebuffer(TexturePointer color, TexturePointer depth) : color(std::move(color)), depth(std::move(depth)), id(create())
{
    glNamedFramebufferTexture(id, GL_COLOR_ATTACHMENT0, this->color->id, 0);
    if (this->depth)
        glNamedFramebufferTexture(id, GL_DEPTH_ATTACHMENT, this->depth->id, 0);
}

Framebuffer::Framebuffer(const TexturePointer& depthLayers, int layer) : depth(depthLayers), id(create())
{
    glNamedFramebufferTextureLayer(id, GL_DEPTH_ATTACHMENT, depth->id, 0, layer);
    glNamedFramebufferDrawBuffer(id, GL_NONE);
}

Framebuffer::~Framebuffer()
{
    glDeleteFramebuffers(1, &id);
}

void Framebuffer::bind() const
{
    const Texture& size = color ? *color : *depth;
    glBindFramebuffer(GL_FRAMEBUFFER, id);
    glViewport(0, 0, size.width, size.height);
}

void Framebuffer::clear(float red, float green, float blue, float alpha) const
{
    const std::array<float, 4> value{red, green, blue, alpha};
    glClearNamedFramebufferfv(id, GL_COLOR, 0, value.data());
    if (depth)
        clearDepth();
}

void Framebuffer::clearDepth() const
{
    const float farthest = 1.0f;
    glDepthMask(GL_TRUE);
    glClearNamedFramebufferfv(id, GL_DEPTH, 0, &farthest);
}

}
