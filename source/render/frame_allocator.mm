#include "render/frame_allocator.h"

#include <algorithm>

namespace beamng {

namespace {

constexpr std::size_t kPageSize = 8u << 20;
constexpr std::size_t kAlignment = 256;

}

void FrameAllocator::begin(int frame)
{
    frame_ = frame;
    page_ = 0;
    used_ = 0;
}

BufferSlice FrameAllocator::upload(const void* data, std::size_t size)
{
    std::vector<id<MTLBuffer>>& pages = pages_[static_cast<std::size_t>(frame_)];
    while (page_ < pages.size() && used_ + size > pages[page_].length) {
        ++page_;
        used_ = 0;
    }
    if (page_ == pages.size())
        pages.push_back([device_ newBufferWithLength:std::max(kPageSize, size) options:MTLResourceStorageModeShared]);
    const BufferSlice slice{pages[page_], used_};
    if (size > 0)
        std::memcpy(static_cast<char*>(slice.buffer.contents) + slice.offset, data, size);
    used_ = (used_ + size + kAlignment - 1) / kAlignment * kAlignment;
    return slice;
}

}
