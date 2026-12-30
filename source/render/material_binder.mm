#include "render/material_binder.h"

#include "platform/log.h"

namespace beamng {

const MaterialBinding& MaterialBinder::bindingFor(const MaterialLibrary& library, const std::string& name)
{
    const auto found = bindings_.find(name);
    if (found != bindings_.end())
        return found->second;
    const std::shared_ptr<const Material> material = library.find(name);
    if (!material)
        log::warning("no material named " + name);
    return bindings_.emplace(name, build(material.get())).first->second;
}

MaterialBinding MaterialBinder::build(const Material* material)
{
    static const Material missing;
    const Material& source = material ? *material : missing;
    MaterialBinding binding;
    binding.uniforms = materialUniforms(source);
    binding.blend = source.blended() ? source.blend : BlendMode::None;
    binding.doubleSided = source.doubleSided;
    binding.castShadows = source.castShadows && !source.blended();
    binding.detail = textures_.color(source.layers[0].detailMap);
    binding.environment = textures_.cube(source.cubemap);
    for (std::size_t i = 0; i < source.layers.size(); ++i) {
        const MaterialLayer& layer = source.layers[i];
        binding.diffuse[i] = textures_.color(layer.diffuseMap);
        binding.normals[i] = textures_.normalMap(layer.normalMap);
        binding.speculars[i] = textures_.color(layer.specularMap);
        binding.painted[i] = layer.instanceColor;
    }
    return binding;
}

}
