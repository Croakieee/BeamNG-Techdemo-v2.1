#pragma once

#include "render/material_uniforms.h"
#include "render/texture_cache.h"
#include "world/material_library.h"

#include <map>
#include <string>

namespace beamng {

struct MaterialBinding {
    MaterialUniforms uniforms{};
    std::array<id<MTLTexture>, kMaxMaterialLayers> diffuse{};
    std::array<id<MTLTexture>, kMaxMaterialLayers> normals{};
    std::array<id<MTLTexture>, kMaxMaterialLayers> speculars{};
    id<MTLTexture> detail = nil;
    id<MTLTexture> environment = nil;
    std::array<bool, kMaxMaterialLayers> painted{};
    BlendMode blend = BlendMode::None;
    bool doubleSided = false;
    bool castShadows = true;
};

class MaterialBinder {
public:
    explicit MaterialBinder(TextureCache& textures) : textures_(textures) {}

    void clear() { bindings_.clear(); }
    const MaterialBinding& bindingFor(const MaterialLibrary& library, const std::string& name);

private:
    MaterialBinding build(const Material* material);

    TextureCache& textures_;
    std::map<std::string, MaterialBinding> bindings_;
};

}
