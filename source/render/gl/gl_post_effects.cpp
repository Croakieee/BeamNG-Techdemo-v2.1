#include "render/gl/gl_post_effects.h"

#include <algorithm>

namespace beamng::gl {

namespace {

constexpr GLenum kSceneFormat = GL_R11F_G11F_B10F;
constexpr GLenum kAlphaFormat = GL_RGBA16F;
constexpr GLenum kLuminanceFormat = GL_R16F;
constexpr GLenum kOcclusionFormat = GL_R8;
constexpr GLenum kDisplayFormat = GL_RGBA8;
constexpr GLenum kDepthFormat = GL_DEPTH_COMPONENT32F;
constexpr GLuint kFirstConstant = 4;
constexpr const char* kNoiseTexture = "core/scripts/client/postFx/noise.png";
constexpr const char* kPlainRamp = "core/scripts/client/postFx/null_color_ramp.png";

FramebufferPointer target(GLenum format, int width, int height, int divisor = 1)
{
    return std::make_unique<Framebuffer>(colorTarget(format, std::max(width / divisor, 1), std::max(height / divisor, 1)));
}

simd_float4 along(float x, float y, float z = 0.0f, float w = 0.0f)
{
    return simd_make_float4(x, y, z, w);
}

}

PostEffects::PostEffects(Programs& programs, Samplers& samplers, TextureCache& textures, FrameAllocator& allocator)
    : programs_(programs), samplers_(samplers), textures_(textures), allocator_(allocator)
{
    for (FramebufferPointer& texture : adapted_) {
        texture = target(kLuminanceFormat, 1, 1);
        texture->clear(1.0f, 1.0f, 1.0f, 1.0f);
    }
}

void PostEffects::resize(int width, int height, int samples)
{
    if (width == width_ && height == height_ && samples == samples_)
        return;
    width_ = width;
    height_ = height;
    samples_ = samples;
    sampled_.reset();
    if (samples > 1) {
        sampled_ = std::make_unique<Framebuffer>(std::make_shared<Texture>(GL_TEXTURE_2D_MULTISAMPLE, kSceneFormat, width, height, 1, 1, samples),
                                                 std::make_shared<Texture>(GL_TEXTURE_2D_MULTISAMPLE, kDepthFormat, width, height, 1, 1, samples));
    }
    const TexturePointer depth = colorTarget(kDepthFormat, width, height);
    scene_ = std::make_unique<Framebuffer>(colorTarget(kSceneFormat, width, height), depth);
    prepass_ = std::make_unique<Framebuffer>(colorTarget(kAlphaFormat, width, height), depth);
    occlusion_ = target(kOcclusionFormat, width, height, 2);
    occlusionSwap_ = target(kOcclusionFormat, width, height, 2);
    focused_ = target(kSceneFormat, width, height);
    for (FramebufferPointer* texture : {&shrunk_, &largeBlur_, &smallBlur_, &focusSwap_})
        *texture = target(kAlphaFormat, width, height, 4);
    bright_ = target(kSceneFormat, width, height, 2);
    bloom_ = target(kSceneFormat, width, height, 8);
    bloomSwap_ = target(kSceneFormat, width, height, 8);
    int divisor = 16;
    for (FramebufferPointer& texture : luminance_) {
        texture = target(kLuminanceFormat, width, height, divisor);
        divisor *= 4;
    }
    display_ = target(kDisplayFormat, width, height);
    rays_ = target(kDisplayFormat, width, height);
    occludedRays_ = target(kSceneFormat, width, height);
}

void PostEffects::resolveScene() const
{
    if (sampled_)
        glBlitNamedFramebuffer(sampled_->id, scene_->id, 0, 0, width_, height_, 0, 0, width_, height_, GL_COLOR_BUFFER_BIT, GL_NEAREST);
}

template <typename Value>
void PostEffects::setConstant(GLuint slot, const Value& value)
{
    const BufferSlice slice = allocator_.upload(&value, sizeof value);
    glBindBufferRange(GL_UNIFORM_BUFFER, kFirstConstant + slot, slice.buffer, slice.offset, slice.size);
}

void PostEffects::draw(const std::string& fragment, const Framebuffer& destination, std::initializer_list<Input> inputs)
{
    destination.bind();
    programs_.use("screen", fragment);
    GLuint unit = 0;
    for (const Input& input : inputs)
        samplers_.bind(unit++, *input.texture, input.nearest ? samplers_.point : samplers_.smooth);
    glDrawArrays(GL_TRIANGLES, 0, 3);
}

void PostEffects::drawOcclusion(const OcclusionSettings& settings, const PostView& view)
{
    const TexturePointer& noise = textures_.color(kNoiseTexture);
    setConstant(0, occlusionUniforms(settings, view));
    occlusion_->bind();
    programs_.use("screen", "occlusion");
    samplers_.bind(0, *prepass_->color, samplers_.point);
    samplers_.bind(1, *noise, samplers_.noise);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    for (int i = 0; i < 2; ++i) {
        setConstant(0, along(0.0f, 1.0f, settings.blurDepthTolerance, settings.blurNormalTolerance));
        draw("occlusion_blur", *occlusionSwap_, {{occlusion_->color}, {prepass_->color, true}});
        setConstant(0, along(1.0f, 0.0f, settings.blurDepthTolerance, settings.blurNormalTolerance));
        draw("occlusion_blur", *occlusion_, {{occlusionSwap_->color}, {prepass_->color, true}});
    }
    occlusionReady_ = true;
}

const Framebuffer& PostEffects::drawFocus(const DepthOfFieldSettings& settings, const PostView& view)
{
    const FocusUniforms uniforms = focusUniforms(settings, view);
    setConstant(0, uniforms);
    draw("focus_shrink", *shrunk_, {{scene_->color}, {prepass_->color, true}});
    setConstant(0, along(0.0f, 1.0f));
    draw("focus_blur", *focusSwap_, {{shrunk_->color}});
    setConstant(0, along(1.0f, 0.0f));
    draw("focus_blur", *largeBlur_, {{focusSwap_->color}});
    draw("focus_circle", *focusSwap_, {{shrunk_->color}, {largeBlur_->color}});
    draw("focus_small_blur", *smallBlur_, {{focusSwap_->color}});
    setConstant(0, uniforms);
    draw("focus_final", *focused_, {{scene_->color}, {smallBlur_->color}, {largeBlur_->color}, {prepass_->color, true}});
    return *focused_;
}

void PostEffects::drawBloom(const TexturePointer& scene, const RangeUniforms& range)
{
    setConstant(0, range);
    setConstant(1, range);
    draw("bright_pass", *bright_, {{scene}, {adapted_[newest_]->color}});
    draw("quarter", *bloom_, {{bright_->color}});
    setConstant(0, along(1.0f, 0.0f));
    draw("bloom_blur", *bloomSwap_, {{bloom_->color}});
    setConstant(0, along(0.0f, 1.0f));
    draw("bloom_blur", *bloom_, {{bloomSwap_->color}});
}

void PostEffects::drawLuminance(const TexturePointer& scene, const RangeUniforms& range)
{
    setConstant(0, range);
    draw("first_luminance", *luminance_[0], {{scene}});
    for (std::size_t i = 1; i < luminance_.size(); ++i)
        draw("quarter", *luminance_[i], {{luminance_[i - 1]->color}});
    const std::size_t next = 1 - newest_;
    draw("adapted_luminance", *adapted_[next], {{luminance_.back()->color}, {adapted_[newest_]->color}});
    newest_ = next;
}

const Framebuffer& PostEffects::drawFinal(const GraphicsSettings& settings, const PostView& view)
{
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_BLEND);
    glDisable(GL_CULL_FACE);
    const RangeUniforms range = rangeUniforms(settings, view);
    const TexturePointer& scene = settings.depthOfField.enabled ? drawFocus(settings.depthOfField, view).color : scene_->color;
    const TexturePointer& ramp = textures_.color(settings.colorRamp.empty() ? kPlainRamp : settings.colorRamp);
    if (settings.highDynamicRange.enabled) {
        drawBloom(scene, range);
        drawLuminance(scene, range);
        draw("combine", *display_, {{scene, true}, {adapted_[newest_]->color}, {bloom_->color}, {ramp}});
    } else {
        setConstant(0, range);
        draw("gamma", *display_, {{scene, true}, {ramp}});
    }
    if (!settings.lightRays.enabled)
        return *display_;
    setConstant(0, rayUniforms(settings.lightRays, view));
    draw("ray_occlude", *occludedRays_, {{display_->color}, {prepass_->color, true}});
    draw("ray", *rays_, {{occludedRays_->color}, {display_->color}});
    return *rays_;
}

}
