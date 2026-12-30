#include "render/post_effects.h"

#include "platform/log.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace beamng {

namespace {

constexpr MTLPixelFormat kSceneFormat = MTLPixelFormatRG11B10Float;
constexpr MTLPixelFormat kAlphaFormat = MTLPixelFormatRGBA16Float;
constexpr MTLPixelFormat kLuminanceFormat = MTLPixelFormatR16Float;
constexpr MTLPixelFormat kOcclusionFormat = MTLPixelFormatR8Unorm;
constexpr const char* kNoiseTexture = "core/scripts/client/postFx/noise.png";
constexpr const char* kPlainRamp = "core/scripts/client/postFx/null_color_ramp.png";

NSUInteger reduced(NSUInteger size, NSUInteger divisor)
{
    return std::max<NSUInteger>(size / divisor, 1);
}

}

PostEffects::PostEffects(id<MTLDevice> device, id<MTLLibrary> library, TextureCache& textures, MTLPixelFormat outputFormat)
    : device_(device), library_(library), textures_(textures), outputFormat_(outputFormat)
{
}

id<MTLTexture> PostEffects::target(NSUInteger width, NSUInteger height, MTLPixelFormat format)
{
    MTLTextureDescriptor* description = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:format width:width height:height mipmapped:NO];
    description.storageMode = MTLStorageModePrivate;
    description.usage = MTLTextureUsageRenderTarget | MTLTextureUsageShaderRead;
    return [device_ newTextureWithDescriptor:description];
}

void PostEffects::resize(NSUInteger width, NSUInteger height, NSUInteger samples, MTLPixelFormat depthFormat)
{
    if (width == width_ && height == height_ && samples == samples_)
        return;
    width_ = width;
    height_ = height;
    samples_ = samples;
    scene_ = target(width, height, kSceneFormat);
    MTLTextureDescriptor* transient = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:kSceneFormat width:width height:height mipmapped:NO];
    transient.storageMode = [device_ supportsFamily:MTLGPUFamilyApple1] ? MTLStorageModeMemoryless : MTLStorageModePrivate;
    transient.usage = MTLTextureUsageRenderTarget;
    transient.textureType = samples > 1 ? MTLTextureType2DMultisample : MTLTextureType2D;
    transient.sampleCount = samples;
    sampled_ = samples > 1 ? [device_ newTextureWithDescriptor:transient] : nil;
    transient.pixelFormat = depthFormat;
    depth_ = [device_ newTextureWithDescriptor:transient];
    transient.textureType = MTLTextureType2D;
    transient.sampleCount = 1;
    prepassDepth_ = [device_ newTextureWithDescriptor:transient];
    prepass_ = target(width, height, kAlphaFormat);
    occlusion_ = target(reduced(width, 2), reduced(height, 2), kOcclusionFormat);
    occlusionSwap_ = target(reduced(width, 2), reduced(height, 2), kOcclusionFormat);
    focused_ = target(width, height, kSceneFormat);
    for (id<MTLTexture> __strong* texture : {&shrunk_, &largeBlur_, &smallBlur_, &focusSwap_})
        *texture = target(reduced(width, 4), reduced(height, 4), kAlphaFormat);
    bright_ = target(reduced(width, 2), reduced(height, 2), kSceneFormat);
    bloom_ = target(reduced(width, 8), reduced(height, 8), kSceneFormat);
    bloomSwap_ = target(reduced(width, 8), reduced(height, 8), kSceneFormat);
    NSUInteger divisor = 16;
    for (id<MTLTexture> __strong& texture : luminance_) {
        texture = target(reduced(width, divisor), reduced(height, divisor), kLuminanceFormat);
        divisor *= 4;
    }
    if (!adapted_[0]) {
        for (id<MTLTexture> __strong& texture : adapted_)
            texture = target(1, 1, kLuminanceFormat);
    }
    display_ = target(width, height, outputFormat_);
    rays_ = target(width, height, kSceneFormat);
}

MTLRenderPassDescriptor* PostEffects::scenePass() const
{
    MTLRenderPassDescriptor* pass = [MTLRenderPassDescriptor renderPassDescriptor];
    pass.colorAttachments[0].texture = sampled_ ?: scene_;
    pass.colorAttachments[0].resolveTexture = sampled_ ? scene_ : nil;
    pass.colorAttachments[0].loadAction = MTLLoadActionClear;
    pass.colorAttachments[0].storeAction = sampled_ ? MTLStoreActionMultisampleResolve : MTLStoreActionStore;
    pass.depthAttachment.texture = depth_;
    pass.depthAttachment.loadAction = MTLLoadActionClear;
    pass.depthAttachment.storeAction = MTLStoreActionDontCare;
    pass.depthAttachment.clearDepth = 1.0;
    return pass;
}

MTLRenderPassDescriptor* PostEffects::prepassPass() const
{
    MTLRenderPassDescriptor* pass = [MTLRenderPassDescriptor renderPassDescriptor];
    pass.colorAttachments[0].texture = prepass_;
    pass.colorAttachments[0].loadAction = MTLLoadActionClear;
    pass.colorAttachments[0].storeAction = MTLStoreActionStore;
    pass.colorAttachments[0].clearColor = MTLClearColorMake(0.0, -1.0, 0.0, 1.0);
    pass.depthAttachment.texture = prepassDepth_;
    pass.depthAttachment.loadAction = MTLLoadActionClear;
    pass.depthAttachment.storeAction = MTLStoreActionDontCare;
    pass.depthAttachment.clearDepth = 1.0;
    return pass;
}

id<MTLRenderPipelineState> PostEffects::pipeline(const std::string& fragment, MTLPixelFormat format)
{
    id<MTLRenderPipelineState> __strong& state = pipelines_[{fragment, format}];
    if (state)
        return state;
    MTLRenderPipelineDescriptor* description = [MTLRenderPipelineDescriptor new];
    description.vertexFunction = [library_ newFunctionWithName:@"screenVertex"];
    description.fragmentFunction = [library_ newFunctionWithName:[NSString stringWithUTF8String:fragment.c_str()]];
    description.colorAttachments[0].pixelFormat = format;
    NSError* error = nil;
    state = [device_ newRenderPipelineStateWithDescriptor:description error:&error];
    if (!state) {
        log::error(fragment + ": " + error.localizedDescription.UTF8String);
        std::exit(EXIT_FAILURE);
    }
    return state;
}

void PostEffects::draw(id<MTLCommandBuffer> commands, const std::string& fragment, id<MTLTexture> destination, std::initializer_list<id<MTLTexture>> inputs,
                       std::initializer_list<Constant> constants)
{
    MTLRenderPassDescriptor* pass = [MTLRenderPassDescriptor renderPassDescriptor];
    pass.colorAttachments[0].texture = destination;
    pass.colorAttachments[0].loadAction = MTLLoadActionDontCare;
    pass.colorAttachments[0].storeAction = MTLStoreActionStore;
    draw(commands, fragment, pass, inputs, constants);
}

void PostEffects::draw(id<MTLCommandBuffer> commands, const std::string& fragment, MTLRenderPassDescriptor* pass,
                       std::initializer_list<id<MTLTexture>> inputs, std::initializer_list<Constant> constants)
{
    id<MTLRenderCommandEncoder> encoder = [commands renderCommandEncoderWithDescriptor:pass];
    [encoder setRenderPipelineState:pipeline(fragment, pass.colorAttachments[0].texture.pixelFormat)];
    NSUInteger index = 0;
    for (id<MTLTexture> input : inputs)
        [encoder setFragmentTexture:input atIndex:index++];
    index = 0;
    for (const Constant& constant : constants)
        [encoder setFragmentBytes:constant.data length:constant.size atIndex:index++];
    [encoder drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:3];
    [encoder endEncoding];
}

void PostEffects::drawOcclusion(id<MTLCommandBuffer> commands, const OcclusionSettings& settings, const PostView& view)
{
    const OcclusionUniforms uniforms = occlusionUniforms(settings, view);
    draw(commands, "occlusionFragment", occlusion_, {prepass_, textures_.color(kNoiseTexture)}, {{&uniforms, sizeof uniforms}});
    const simd_float4 vertical = simd_make_float4(0.0f, 1.0f, settings.blurDepthTolerance, settings.blurNormalTolerance);
    const simd_float4 horizontal = simd_make_float4(1.0f, 0.0f, settings.blurDepthTolerance, settings.blurNormalTolerance);
    for (int i = 0; i < 2; ++i) {
        draw(commands, "occlusionBlurFragment", occlusionSwap_, {occlusion_, prepass_}, {{&vertical, sizeof vertical}});
        draw(commands, "occlusionBlurFragment", occlusion_, {occlusionSwap_, prepass_}, {{&horizontal, sizeof horizontal}});
    }
    occlusionReady_ = true;
}

id<MTLTexture> PostEffects::drawFocus(id<MTLCommandBuffer> commands, const DepthOfFieldSettings& settings, const PostView& view)
{
    const FocusUniforms uniforms = focusUniforms(settings, view);
    const simd_float4 vertical = simd_make_float4(0.0f, 1.0f, 0.0f, 0.0f);
    const simd_float4 horizontal = simd_make_float4(1.0f, 0.0f, 0.0f, 0.0f);
    draw(commands, "focusShrinkFragment", shrunk_, {scene_, prepass_}, {{&uniforms, sizeof uniforms}});
    draw(commands, "focusBlurFragment", focusSwap_, {shrunk_}, {{&vertical, sizeof vertical}});
    draw(commands, "focusBlurFragment", largeBlur_, {focusSwap_}, {{&horizontal, sizeof horizontal}});
    draw(commands, "focusCircleFragment", focusSwap_, {shrunk_, largeBlur_}, {});
    draw(commands, "focusSmallBlurFragment", smallBlur_, {focusSwap_}, {});
    draw(commands, "focusFinalFragment", focused_, {scene_, smallBlur_, largeBlur_, prepass_}, {{&uniforms, sizeof uniforms}});
    return focused_;
}

void PostEffects::drawBloom(id<MTLCommandBuffer> commands, id<MTLTexture> scene, const RangeUniforms& range)
{
    const simd_float4 horizontal = simd_make_float4(1.0f, 0.0f, 0.0f, 0.0f);
    const simd_float4 vertical = simd_make_float4(0.0f, 1.0f, 0.0f, 0.0f);
    draw(commands, "brightPassFragment", bright_, {scene, adapted_[newest_]}, {{&range, sizeof range}});
    draw(commands, "quarterFragment", bloom_, {bright_}, {});
    draw(commands, "bloomBlurFragment", bloomSwap_, {bloom_}, {{&horizontal, sizeof horizontal}, {&range, sizeof range}});
    draw(commands, "bloomBlurFragment", bloom_, {bloomSwap_}, {{&vertical, sizeof vertical}, {&range, sizeof range}});
}

void PostEffects::drawLuminance(id<MTLCommandBuffer> commands, id<MTLTexture> scene, const RangeUniforms& range)
{
    draw(commands, "firstLuminanceFragment", luminance_[0], {scene}, {{&range, sizeof range}});
    for (std::size_t i = 1; i < luminance_.size(); ++i)
        draw(commands, "quarterFragment", luminance_[i], {luminance_[i - 1]}, {});
    const std::size_t next = 1 - newest_;
    draw(commands, "adaptedLuminanceFragment", adapted_[next], {luminance_.back(), adapted_[newest_]}, {{&range, sizeof range}});
    newest_ = next;
}

void PostEffects::drawFinal(id<MTLCommandBuffer> commands, MTLRenderPassDescriptor* output, const GraphicsSettings& settings, const PostView& view)
{
    if (!adaptationReady_) {
        MTLRenderPassDescriptor* clear = [MTLRenderPassDescriptor renderPassDescriptor];
        clear.colorAttachments[0].texture = adapted_[newest_];
        clear.colorAttachments[0].loadAction = MTLLoadActionClear;
        clear.colorAttachments[0].clearColor = MTLClearColorMake(1.0, 1.0, 1.0, 1.0);
        [[commands renderCommandEncoderWithDescriptor:clear] endEncoding];
        adaptationReady_ = true;
    }
    const HighDynamicRangeSettings& high = settings.highDynamicRange;
    const RangeUniforms range = rangeUniforms(settings, view);

    id<MTLTexture> scene = settings.depthOfField.enabled ? drawFocus(commands, settings.depthOfField, view) : scene_;
    id<MTLTexture> ramp = textures_.color(settings.colorRamp.empty() ? kPlainRamp : settings.colorRamp);
    MTLRenderPassDescriptor* display = output;
    if (settings.lightRays.enabled) {
        display = [MTLRenderPassDescriptor renderPassDescriptor];
        display.colorAttachments[0].texture = display_;
        display.colorAttachments[0].storeAction = MTLStoreActionStore;
    }
    if (high.enabled) {
        drawBloom(commands, scene, range);
        drawLuminance(commands, scene, range);
        draw(commands, "combineFragment", display, {scene, adapted_[newest_], bloom_, ramp}, {{&range, sizeof range}});
    } else {
        draw(commands, "gammaFragment", display, {scene, ramp}, {{&range, sizeof range}});
    }
    if (!settings.lightRays.enabled)
        return;
    const RayUniforms rays = rayUniforms(settings.lightRays, view);
    draw(commands, "rayOccludeFragment", rays_, {display_, prepass_}, {{&rays, sizeof rays}});
    draw(commands, "rayFragment", output, {rays_, display_}, {{&rays, sizeof rays}});
}

void PostEffects::drawPictures(id<MTLCommandBuffer> commands, id<MTLTexture> destination, const std::vector<OverlayPicture>& pictures)
{
    if (!pictures_) {
        MTLRenderPipelineDescriptor* description = [MTLRenderPipelineDescriptor new];
        description.vertexFunction = [library_ newFunctionWithName:@"pictureVertex"];
        description.fragmentFunction = [library_ newFunctionWithName:@"pictureFragment"];
        MTLRenderPipelineColorAttachmentDescriptor* color = description.colorAttachments[0];
        color.pixelFormat = destination.pixelFormat;
        color.blendingEnabled = YES;
        color.destinationRGBBlendFactor = MTLBlendFactorOneMinusSourceAlpha;
        color.destinationAlphaBlendFactor = MTLBlendFactorOneMinusSourceAlpha;
        pictures_ = [device_ newRenderPipelineStateWithDescriptor:description error:nil];
    }
    MTLRenderPassDescriptor* pass = [MTLRenderPassDescriptor renderPassDescriptor];
    pass.colorAttachments[0].texture = destination;
    pass.colorAttachments[0].loadAction = MTLLoadActionLoad;
    pass.colorAttachments[0].storeAction = MTLStoreActionStore;
    id<MTLRenderCommandEncoder> encoder = [commands renderCommandEncoderWithDescriptor:pass];
    [encoder setRenderPipelineState:pictures_];
    for (const OverlayPicture& picture : pictures) {
        [encoder setVertexBytes:&picture.area length:sizeof picture.area atIndex:0];
        [encoder setFragmentTexture:picture.texture atIndex:0];
        [encoder drawPrimitives:MTLPrimitiveTypeTriangleStrip vertexStart:0 vertexCount:4];
    }
    [encoder endEncoding];
}

}
