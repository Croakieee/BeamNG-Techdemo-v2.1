#include "render/gl/gl_water.h"

#include <algorithm>

namespace beamng::gl {

namespace {

constexpr int kRefractionDivisor = 2;
constexpr GLuint kWaterBlock = 3;

FramebufferPointer view(int width, int height)
{
    return std::make_unique<Framebuffer>(colorTarget(GL_R11F_G11F_B10F, width, height), colorTarget(GL_DEPTH_COMPONENT32F, width, height));
}

}

WaterSurfaces::WaterSurfaces(Samplers& samplers, TextureCache& textures, FrameAllocator& allocator)
    : samplers_(samplers), textures_(textures), allocator_(allocator)
{
}

void WaterSurfaces::reset(std::size_t count)
{
    for (const Surface& surface : surfaces_)
        glDeleteQueries(static_cast<GLsizei>(kFrames), surface.queries.data());
    surfaces_.clear();
    surfaces_.resize(count);
    for (Surface& surface : surfaces_)
        glCreateQueries(GL_ANY_SAMPLES_PASSED, static_cast<GLsizei>(kFrames), surface.queries.data());
}

void WaterSurfaces::resize(int width, int height)
{
    width = std::max(width / kRefractionDivisor, 1);
    height = std::max(height / kRefractionDivisor, 1);
    if (!refraction_ || refraction_->color->width != width || refraction_->color->height != height)
        refraction_ = view(width, height);
}

void WaterSurfaces::beginFrame()
{
    frame_ = (frame_ + 1) % kFrames;
    for (Surface& surface : surfaces_) {
        GLint visible = GL_FALSE;
        if (std::exchange(surface.counted[frame_], false))
            glGetQueryObjectiv(surface.queries[frame_], GL_QUERY_RESULT, &visible);
        surface.unseenFrames = visible != GL_FALSE ? 0 : std::min(surface.unseenFrames + 1, kPatience);
    }
}

void WaterSurfaces::beginCounting(std::size_t index)
{
    glBeginQuery(GL_ANY_SAMPLES_PASSED, surfaces_[index].queries[frame_]);
    surfaces_[index].counted[frame_] = true;
}

void WaterSurfaces::endCounting()
{
    glEndQuery(GL_ANY_SAMPLES_PASSED);
}

const Framebuffer& WaterSurfaces::reflection(std::size_t index, const WaterVolume& water)
{
    Surface& surface = surfaces_[index];
    if (!surface.reflection) {
        const int size = std::clamp(water.reflectionSize, 64, 2048);
        surface.reflection = view(size, size);
    }
    return *surface.reflection;
}

int WaterSurfaces::bind(std::size_t index, const WaterVolume& water, bool refracted, bool reflected)
{
    const WaterUniforms values = waterUniforms(water, refracted, reflected);
    const BufferSlice slice = allocator_.upload(&values, sizeof values);
    const Surface& surface = surfaces_[index];
    glBindBufferRange(GL_UNIFORM_BUFFER, kWaterBlock, slice.buffer, slice.offset, slice.size);
    samplers_.bind(0, *textures_.normalMap(water.rippleTexture), samplers_.surface);
    samplers_.bind(1, *refraction_->color, samplers_.smooth);
    samplers_.bind(2, *refraction_->depth, samplers_.point);
    samplers_.bind(3, surface.reflection ? *surface.reflection->color : *textures_.white(), samplers_.smooth);
    samplers_.bind(4, *textures_.cube(water.cubemap), samplers_.clamped);
    samplers_.bind(5, *textures_.color(water.foamTexture), samplers_.surface);
    samplers_.bind(6, *textures_.color(water.gradientTexture), samplers_.clamped);
    return static_cast<int>(values.grid.x * values.grid.y) * 6;
}

}
