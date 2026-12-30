#include "render/gl/gl_frame_allocator.h"

#include <algorithm>
#include <cstring>

namespace beamng::gl {

namespace {

constexpr std::size_t kPageSize = 8 * 1024 * 1024;
constexpr GLbitfield kMapping = GL_MAP_WRITE_BIT | GL_MAP_PERSISTENT_BIT | GL_MAP_COHERENT_BIT;
constexpr GLuint64 kLongestWait = 2'000'000'000;

}

FrameAllocator::FrameAllocator()
{
    for (const GLenum name : {GL_UNIFORM_BUFFER_OFFSET_ALIGNMENT, GL_SHADER_STORAGE_BUFFER_OFFSET_ALIGNMENT}) {
        GLint required = 0;
        glGetIntegerv(name, &required);
        alignment_ = std::max(alignment_, static_cast<std::size_t>(required));
    }
}

FrameAllocator::~FrameAllocator()
{
    for (const Frame& frame : frames_) {
        if (frame.finished)
            glDeleteSync(frame.finished);
    }
}

void FrameAllocator::begin()
{
    frame_ = (frame_ + 1) % kFrames;
    page_ = 0;
    used_ = 0;
    Frame& frame = frames_[frame_];
    if (!frame.finished)
        return;
    glClientWaitSync(frame.finished, GL_SYNC_FLUSH_COMMANDS_BIT, kLongestWait);
    glDeleteSync(frame.finished);
    frame.finished = nullptr;
}

void FrameAllocator::end()
{
    frames_[frame_].finished = glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0);
}

BufferSlice FrameAllocator::upload(const void* data, std::size_t size)
{
    std::vector<Page>& pages = frames_[frame_].pages;
    while (page_ < pages.size() && used_ + size > pages[page_].size) {
        ++page_;
        used_ = 0;
    }
    if (page_ == pages.size()) {
        Page page;
        page.size = std::max(size, kPageSize);
        page.buffer = Buffer(nullptr, page.size, kMapping);
        page.memory = static_cast<unsigned char*>(glMapNamedBufferRange(page.buffer.id(), 0, static_cast<GLsizeiptr>(page.size), kMapping));
        pages.push_back(std::move(page));
    }
    const Page& page = pages[page_];
    std::memcpy(page.memory + used_, data, size);
    const BufferSlice slice{page.buffer.id(), static_cast<GLintptr>(used_), static_cast<GLsizeiptr>(size)};
    used_ += (size + alignment_ - 1) / alignment_ * alignment_;
    return slice;
}

}
