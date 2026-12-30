#pragma once

#include "render/gl/gl_texture_cache.h"
#include "render/material_uniforms.h"

#include <map>
#include <string>

namespace beamng::gl {

struct MaterialBinding {
    MaterialUniforms uniforms{};
    std::array<TexturePointer, kMaxMaterialLayers> diffuse;
    std::array<TexturePointer, kMaxMaterialLayers> normals;
    std::array<TexturePointer, kMaxMaterialLayers> speculars;
    TexturePointer detail;
    TexturePointer environment;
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
    MaterialBinding build(const Material& source);

    TextureCache& textures_;
    std::map<std::string, MaterialBinding> bindings_;
};

}
