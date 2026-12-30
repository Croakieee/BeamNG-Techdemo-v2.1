#pragma once

#include "render/effect_uniforms.h"
#include "render/gl/gl_frame_allocator.h"
#include "render/gl/gl_programs.h"
#include "render/gl/gl_samplers.h"
#include "render/gl/gl_texture_cache.h"

#include <array>
#include <initializer_list>
#include <string>

namespace beamng::gl {

class PostEffects {
public:
    PostEffects(Programs& programs, Samplers& samplers, TextureCache& textures, FrameAllocator& allocator);

    void resize(int width, int height, int samples);
    const Framebuffer& scene() const { return sampled_ ? *sampled_ : *scene_; }
    void resolveScene() const;
    const Framebuffer& prepass() const { return *prepass_; }
    const TexturePointer& occlusion() const { return occlusionReady_ ? occlusion_->color : textures_.white(); }

    void skipOcclusion() { occlusionReady_ = false; }
    void drawOcclusion(const OcclusionSettings& settings, const PostView& view);
    const Framebuffer& drawFinal(const GraphicsSettings& settings, const PostView& view);

private:
    struct Input {
        const TexturePointer& texture;
        bool nearest = false;
    };

    template <typename Value>
    void setConstant(GLuint slot, const Value& value);
    void draw(const std::string& fragment, const Framebuffer& destination, std::initializer_list<Input> inputs);
    const Framebuffer& drawFocus(const DepthOfFieldSettings& settings, const PostView& view);
    void drawBloom(const TexturePointer& scene, const RangeUniforms& range);
    void drawLuminance(const TexturePointer& scene, const RangeUniforms& range);

    Programs& programs_;
    Samplers& samplers_;
    TextureCache& textures_;
    FrameAllocator& allocator_;
    int width_ = 0;
    int height_ = 0;
    int samples_ = 0;
    FramebufferPointer sampled_;
    FramebufferPointer scene_;
    FramebufferPointer prepass_;
    FramebufferPointer occlusion_;
    FramebufferPointer occlusionSwap_;
    FramebufferPointer focused_;
    FramebufferPointer shrunk_;
    FramebufferPointer largeBlur_;
    FramebufferPointer smallBlur_;
    FramebufferPointer focusSwap_;
    FramebufferPointer bright_;
    FramebufferPointer bloom_;
    FramebufferPointer bloomSwap_;
    std::array<FramebufferPointer, 4> luminance_;
    std::array<FramebufferPointer, 2> adapted_;
    FramebufferPointer display_;
    FramebufferPointer occludedRays_;
    FramebufferPointer rays_;
    std::size_t newest_ = 0;
    bool occlusionReady_ = false;
};

}
