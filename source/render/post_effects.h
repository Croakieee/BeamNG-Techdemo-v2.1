#pragma once

#include "game/graphics_settings.h"
#include "render/effect_uniforms.h"
#include "render/overlay_picture.h"
#include "render/shader_types.h"
#include "render/texture_cache.h"

#include <initializer_list>
#include <map>
#include <string>
#include <vector>

namespace beamng {

class PostEffects {
public:
    PostEffects(id<MTLDevice> device, id<MTLLibrary> library, TextureCache& textures, MTLPixelFormat outputFormat);

    void resize(NSUInteger width, NSUInteger height, NSUInteger samples, MTLPixelFormat depthFormat);
    MTLRenderPassDescriptor* scenePass() const;
    MTLRenderPassDescriptor* prepassPass() const;
    id<MTLTexture> prepass() const { return prepass_; }
    id<MTLTexture> occlusion() const { return occlusionReady_ ? occlusion_ : nil; }

    void drawOcclusion(id<MTLCommandBuffer> commands, const OcclusionSettings& settings, const PostView& view);
    void skipOcclusion() { occlusionReady_ = false; }
    void drawPictures(id<MTLCommandBuffer> commands, id<MTLTexture> destination, const std::vector<OverlayPicture>& pictures);
    void drawFinal(id<MTLCommandBuffer> commands, MTLRenderPassDescriptor* output, const GraphicsSettings& settings, const PostView& view);

private:
    struct Constant {
        const void* data;
        std::size_t size;
    };

    id<MTLTexture> target(NSUInteger width, NSUInteger height, MTLPixelFormat format);
    id<MTLRenderPipelineState> pipeline(const std::string& fragment, MTLPixelFormat format);
    void draw(id<MTLCommandBuffer> commands, const std::string& fragment, id<MTLTexture> destination, std::initializer_list<id<MTLTexture>> inputs,
              std::initializer_list<Constant> constants);
    void draw(id<MTLCommandBuffer> commands, const std::string& fragment, MTLRenderPassDescriptor* pass, std::initializer_list<id<MTLTexture>> inputs,
              std::initializer_list<Constant> constants);
    id<MTLTexture> drawFocus(id<MTLCommandBuffer> commands, const DepthOfFieldSettings& settings, const PostView& view);
    void drawBloom(id<MTLCommandBuffer> commands, id<MTLTexture> scene, const RangeUniforms& range);
    void drawLuminance(id<MTLCommandBuffer> commands, id<MTLTexture> scene, const RangeUniforms& range);

    id<MTLDevice> device_;
    id<MTLLibrary> library_;
    TextureCache& textures_;
    MTLPixelFormat outputFormat_;
    id<MTLRenderPipelineState> pictures_ = nil;
    std::map<std::pair<std::string, MTLPixelFormat>, id<MTLRenderPipelineState>> pipelines_;

    NSUInteger width_ = 0;
    NSUInteger height_ = 0;
    NSUInteger samples_ = 0;
    id<MTLTexture> sampled_ = nil;
    id<MTLTexture> depth_ = nil;
    id<MTLTexture> scene_ = nil;
    id<MTLTexture> prepass_ = nil;
    id<MTLTexture> prepassDepth_ = nil;
    id<MTLTexture> occlusion_ = nil;
    id<MTLTexture> occlusionSwap_ = nil;
    id<MTLTexture> focused_ = nil;
    id<MTLTexture> shrunk_ = nil;
    id<MTLTexture> largeBlur_ = nil;
    id<MTLTexture> smallBlur_ = nil;
    id<MTLTexture> focusSwap_ = nil;
    id<MTLTexture> bright_ = nil;
    id<MTLTexture> bloom_ = nil;
    id<MTLTexture> bloomSwap_ = nil;
    std::array<id<MTLTexture>, 4> luminance_{};
    std::array<id<MTLTexture>, 2> adapted_{};
    id<MTLTexture> display_ = nil;
    id<MTLTexture> rays_ = nil;
    std::size_t newest_ = 0;
    bool adaptationReady_ = false;
    bool occlusionReady_ = false;
};

}
