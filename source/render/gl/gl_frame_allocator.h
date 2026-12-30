#pragma once

#include "render/gl/gl_objects.h"

#include <array>
#include <cstddef>
#include <vector>

namespace beamng::gl {

struct BufferSlice {
    GLuint buffer = 0;
    GLintptr offset = 0;
    GLsizeiptr size = 0;
};

class FrameAllocator {
public:
    FrameAllocator();
    ~FrameAllocator();
    FrameAllocator(const FrameAllocator&) = delete;
    FrameAllocator& operator=(const FrameAllocator&) = delete;

    void begin();
    void end();
    BufferSlice upload(const void* data, std::size_t size);

    template <typename Value>
    BufferSlice upload(const std::vector<Value>& values) { return upload(values.data(), values.size() * sizeof(Value)); }

private:
    static constexpr std::size_t kFrames = 3;

    struct Page {
        Buffer buffer;
        unsigned char* memory = nullptr;
        std::size_t size = 0;
    };

    struct Frame {
        std::vector<Page> pages;
        GLsync finished = nullptr;
    };

    std::array<Frame, kFrames> frames_;
    std::size_t alignment_ = 256;
    std::size_t frame_ = 0;
    std::size_t page_ = 0;
    std::size_t used_ = 0;
};

}
