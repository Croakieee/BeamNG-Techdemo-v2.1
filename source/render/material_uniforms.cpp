#include "render/material_uniforms.h"

namespace beamng {

MaterialUniforms materialUniforms(const Material& source)
{
    MaterialUniforms result{};
    result.layerCount = source.layerCount;
    result.opaque = source.blended() ? 0 : 1;
    result.alphaTest = source.alphaTest ? 1 : 0;
    result.alphaReference = source.alphaReference;
    result.reflective = source.reflective() ? 1 : 0;
    result.opacity = 1.0f;
    for (std::size_t i = 0; i < source.layers.size(); ++i) {
        const MaterialLayer& layer = source.layers[i];
        LayerUniforms& uniforms = result.layers[i];
        uniforms.diffuseColor = simd_make_float4(layer.diffuseColor.r, layer.diffuseColor.g, layer.diffuseColor.b, layer.diffuseColor.a);
        uniforms.specularColorAndPower = simd_make_float4(layer.specularColor.r, layer.specularColor.g, layer.specularColor.b, layer.specularPower);
        uniforms.detailScale = layer.detailScale;
        uniforms.flags = (layer.normalMap.empty() ? 0u : LAYER_NORMAL_MAP) | (layer.specularMap.empty() ? 0u : LAYER_SPECULAR_MAP)
                       | (layer.emissive ? LAYER_EMISSIVE : 0u) | (layer.glow ? LAYER_GLOW : 0u) | (layer.detailMap.empty() ? 0u : LAYER_DETAIL_MAP);
    }
    return result;
}

}
