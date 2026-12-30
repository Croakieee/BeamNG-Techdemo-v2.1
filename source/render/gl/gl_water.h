#pragma once

#include "render/gl/gl_frame_allocator.h"
#include "render/gl/gl_samplers.h"
#include "render/gl/gl_texture_cache.h"
#include "render/water_uniforms.h"

#include <array>
#include <vector>

namespace beamng::gl {

class WaterSurfaces {
public:
    WaterSurfaces(Samplers& samplers, TextureCache& textures, FrameAllocator& allocator);
    ~WaterSurfaces() { reset(0); }

    void reset(std::size_t count);
    void resize(int width, int height);
    void beginFrame();

    bool seen(std::size_t index) const { return surfaces_[index].unseenFrames < kPatience; }
    const Framebuffer& refraction() const { return *refraction_; }
    const Framebuffer& reflection(std::size_t index, const WaterVolume& water);
    int bind(std::size_t index, const WaterVolume& water, bool refracted, bool reflected);
    void beginCounting(std::size_t index);
    void endCounting();

private:
    static constexpr int kPatience = 30;
    static constexpr std::size_t kFrames = 3;

    struct Surface {
        FramebufferPointer reflection;
        std::array<GLuint, kFrames> queries{};
        std::array<bool, kFrames> counted{};
        int unseenFrames = kPatience;
    };

    Samplers& samplers_;
    TextureCache& textures_;
    FrameAllocator& allocator_;
    FramebufferPointer refraction_;
    std::vector<Surface> surfaces_;
    std::size_t frame_ = 0;
};

}
