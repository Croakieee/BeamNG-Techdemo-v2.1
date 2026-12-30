#pragma once

#import <Metal/Metal.h>

#include <array>
#include <cstring>
#include <vector>

namespace beamng {

constexpr int kFramesInFlight = 3;

struct BufferSlice {
    id<MTLBuffer> buffer = nil;
    NSUInteger offset = 0;
};

class FrameAllocator {
public:
    explicit FrameAllocator(id<MTLDevice> device) : device_(device) {}

    void begin(int frame);
    BufferSlice upload(const void* data, std::size_t size);

    template <typename Value>
    BufferSlice upload(const std::vector<Value>& values) { return upload(values.data(), values.size() * sizeof(Value)); }

private:
    id<MTLDevice> device_;
    std::array<std::vector<id<MTLBuffer>>, kFramesInFlight> pages_;
    int frame_ = 0;
    std::size_t page_ = 0;
    std::size_t used_ = 0;
};

}
