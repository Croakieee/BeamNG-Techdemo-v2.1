#pragma once

#include "render/gl/gl_functions.h"

#include <cstddef>
#include <memory>
#include <utility>

namespace beamng::gl {

class Texture {
public:
    Texture(GLenum target, GLenum format, int width, int height, int levels = 1, int layers = 1, int samples = 1);
    ~Texture();
    Texture(const Texture&) = delete;
    Texture& operator=(const Texture&) = delete;

    const GLuint id;
    const GLenum format;
    const int width;
    const int height;
    const int levels;

private:
    static GLuint create(GLenum target);
};

using TexturePointer = std::shared_ptr<Texture>;

TexturePointer colorTarget(GLenum format, int width, int height);

class Buffer {
public:
    Buffer() = default;
    Buffer(const void* data, std::size_t size, GLbitfield flags = 0);
    ~Buffer();
    Buffer(Buffer&& other) noexcept : id_(std::exchange(other.id_, 0)) {}
    Buffer& operator=(Buffer&& other) noexcept
    {
        std::swap(id_, other.id_);
        return *this;
    }

    GLuint id() const { return id_; }

private:
    GLuint id_ = 0;
};

class Framebuffer {
public:
    explicit Framebuffer(TexturePointer color, TexturePointer depth = nullptr);
    Framebuffer(const TexturePointer& depthLayers, int layer);
    ~Framebuffer();
    Framebuffer(const Framebuffer&) = delete;
    Framebuffer& operator=(const Framebuffer&) = delete;

    void bind() const;
    void clear(float red, float green, float blue, float alpha) const;
    void clearDepth() const;

    const TexturePointer color;
    const TexturePointer depth;
    const GLuint id;

private:
    static GLuint create();
};

using FramebufferPointer = std::unique_ptr<Framebuffer>;

}
