#include "render/water_renderer.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace beamng {

namespace {

constexpr NSUInteger kRefractionDivisor = 2;

}

WaterRenderer::WaterRenderer(id<MTLDevice> device, TextureCache& textures) : device_(device), textures_(textures)
{
}

id<MTLTexture> WaterRenderer::target(NSUInteger width, NSUInteger height, MTLPixelFormat format, bool readable) const
{
    MTLTextureDescriptor* description = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:format width:width height:height mipmapped:NO];
    description.storageMode = MTLStorageModePrivate;
    description.usage = MTLTextureUsageRenderTarget | (readable ? MTLTextureUsageShaderRead : MTLTextureUsageUnknown);
    return [device_ newTextureWithDescriptor:description];
}

void WaterRenderer::reset(const Level& level)
{
    surfaces_.assign(level.waters.size(), {});
    for (id<MTLBuffer> __strong& buffer : visibility_)
        buffer = level.waters.empty() ? nil : [device_ newBufferWithLength:level.waters.size() * sizeof(std::uint64_t) options:MTLResourceStorageModeShared];
}

void WaterRenderer::resize(NSUInteger width, NSUInteger height, MTLPixelFormat colorFormat, MTLPixelFormat depthFormat)
{
    width = std::max<NSUInteger>(width / kRefractionDivisor, 1);
    height = std::max<NSUInteger>(height / kRefractionDivisor, 1);
    if (refraction_ && refraction_.width == width && refraction_.height == height)
        return;
    colorFormat_ = colorFormat;
    depthFormat_ = depthFormat;
    refraction_ = target(width, height, colorFormat, true);
    refractionDepth_ = target(width, height, depthFormat, true);
}

void WaterRenderer::beginFrame(int frame)
{
    frame_ = frame;
    if (surfaces_.empty())
        return;
    auto* samples = static_cast<std::uint64_t*>(visibility().contents);
    for (std::size_t i = 0; i < surfaces_.size(); ++i)
        surfaces_[i].unseenFrames = samples[i] > 0 ? 0 : std::min(surfaces_[i].unseenFrames + 1, kPatience);
    std::memset(samples, 0, surfaces_.size() * sizeof(std::uint64_t));
}

MTLRenderPassDescriptor* WaterRenderer::pass(id<MTLTexture> color, id<MTLTexture> depth, MTLStoreAction depthAction)
{
    MTLRenderPassDescriptor* description = [MTLRenderPassDescriptor renderPassDescriptor];
    description.colorAttachments[0].texture = color;
    description.colorAttachments[0].loadAction = MTLLoadActionClear;
    description.colorAttachments[0].storeAction = MTLStoreActionStore;
    description.depthAttachment.texture = depth;
    description.depthAttachment.loadAction = MTLLoadActionClear;
    description.depthAttachment.storeAction = depthAction;
    description.depthAttachment.clearDepth = 1.0;
    return description;
}

MTLRenderPassDescriptor* WaterRenderer::refractionPass() const
{
    return pass(refraction_, refractionDepth_, MTLStoreActionStore);
}

MTLRenderPassDescriptor* WaterRenderer::reflectionPass(std::size_t index, const WaterVolume& water)
{
    Surface& surface = surfaces_[index];
    if (!surface.reflection) {
        const auto size = static_cast<NSUInteger>(std::clamp(water.reflectionSize, 64, 2048));
        surface.reflection = target(size, size, colorFormat_, true);
        surface.reflectionDepth = target(size, size, depthFormat_, false);
    }
    return pass(surface.reflection, surface.reflectionDepth, MTLStoreActionDontCare);
}

simd_float2 WaterRenderer::refractionPixel() const
{
    return simd_make_float2(1.0f / static_cast<float>(refraction_.width), 1.0f / static_cast<float>(refraction_.height));
}

NSUInteger WaterRenderer::bind(id<MTLRenderCommandEncoder> encoder, std::size_t index, const WaterVolume& water, bool refracted, bool reflected)
{
    const WaterUniforms values = waterUniforms(water, refracted, reflected);
    [encoder setVertexBytes:&values length:sizeof values atIndex:1];
    [encoder setFragmentBytes:&values length:sizeof values atIndex:1];
    [encoder setFragmentTexture:textures_.normalMap(water.rippleTexture) atIndex:0];
    [encoder setFragmentTexture:refraction_ atIndex:1];
    [encoder setFragmentTexture:refractionDepth_ atIndex:2];
    [encoder setFragmentTexture:surfaces_[index].reflection ?: textures_.white() atIndex:3];
    [encoder setFragmentTexture:textures_.cube(water.cubemap) atIndex:4];
    [encoder setFragmentTexture:textures_.color(water.foamTexture) atIndex:5];
    [encoder setFragmentTexture:textures_.color(water.gradientTexture) atIndex:6];
    return static_cast<NSUInteger>(values.grid.x * values.grid.y) * 6;
}

}
