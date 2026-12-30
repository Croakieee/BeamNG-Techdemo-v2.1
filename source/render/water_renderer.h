#pragma once

#include "render/shader_types.h"
#include "render/texture_cache.h"
#include "render/water_uniforms.h"
#include "world/level.h"

#include <array>
#include <vector>

namespace beamng {

class WaterRenderer {
public:
    WaterRenderer(id<MTLDevice> device, TextureCache& textures);

    void reset(const Level& level);
    void resize(NSUInteger width, NSUInteger height, MTLPixelFormat colorFormat, MTLPixelFormat depthFormat);
    void beginFrame(int frame);

    bool seen(std::size_t index) const { return surfaces_[index].unseenFrames < kPatience; }
    MTLRenderPassDescriptor* refractionPass() const;
    MTLRenderPassDescriptor* reflectionPass(std::size_t index, const WaterVolume& water);
    simd_float2 refractionPixel() const;
    id<MTLBuffer> visibility() const { return visibility_[static_cast<std::size_t>(frame_)]; }

    NSUInteger bind(id<MTLRenderCommandEncoder> encoder, std::size_t index, const WaterVolume& water, bool refracted, bool reflected);

private:
    static constexpr int kPatience = 30;
    static constexpr int kFrames = 3;

    struct Surface {
        id<MTLTexture> reflection = nil;
        id<MTLTexture> reflectionDepth = nil;
        int unseenFrames = kPatience;
    };

    id<MTLTexture> target(NSUInteger width, NSUInteger height, MTLPixelFormat format, bool readable) const;
    static MTLRenderPassDescriptor* pass(id<MTLTexture> color, id<MTLTexture> depth, MTLStoreAction depthAction);

    id<MTLDevice> device_;
    TextureCache& textures_;
    MTLPixelFormat colorFormat_ = MTLPixelFormatInvalid;
    MTLPixelFormat depthFormat_ = MTLPixelFormatInvalid;
    id<MTLTexture> refraction_ = nil;
    id<MTLTexture> refractionDepth_ = nil;
    std::array<id<MTLBuffer>, kFrames> visibility_{};
    std::vector<Surface> surfaces_;
    int frame_ = 0;
};

}
