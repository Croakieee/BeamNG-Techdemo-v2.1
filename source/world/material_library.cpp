#include "world/material_library.h"

#include "platform/file_system.h"
#include "platform/log.h"

#include <algorithm>

namespace beamng {

namespace {

std::string directoryOf(const std::string& path)
{
    const std::size_t slash = path.rfind('/');
    return slash == std::string::npos ? std::string{} : path.substr(0, slash + 1);
}

std::string withKnownExtension(const std::string& path)
{
    if (files::fileExists(path))
        return path;
    const std::size_t dot = path.rfind('.');
    const std::size_t slash = path.rfind('/');
    const bool hasExtension = dot != std::string::npos && (slash == std::string::npos || dot > slash) && path.size() - dot <= 5;
    const std::string stem = hasExtension ? path.substr(0, dot) : path;
    for (const char* extension : {".dds", ".png", ".jpg", ".tga"}) {
        if (files::fileExists(stem + extension))
            return stem + extension;
        if (files::fileExists(path + extension))
            return path + extension;
    }
    return {};
}

BlendMode blendModeOf(const std::string& name)
{
    if (torque::sameText(name, "None"))
        return BlendMode::None;
    if (torque::sameText(name, "Add"))
        return BlendMode::Add;
    if (torque::sameText(name, "AddAlpha"))
        return BlendMode::AddAlpha;
    if (torque::sameText(name, "Sub"))
        return BlendMode::Subtract;
    if (torque::sameText(name, "Mul"))
        return BlendMode::Multiply;
    return BlendMode::Mix;
}

std::shared_ptr<const Material> buildMaterial(const torque::Interpreter& scripts, const torque::SimObject& object)
{
    const std::string directory = directoryOf(object.sourceFile);
    auto material = std::make_shared<Material>();
    material->name = object.name();
    material->layerCount = 1;
    for (int i = 0; i < kMaxMaterialLayers; ++i) {
        const std::string index = std::to_string(i);
        const auto field = [&](const char* name) {
            const std::string value = object.get(name + index);
            return value.empty() && i == 0 ? object.get(name) : value;
        };
        MaterialLayer& layer = material->layers[static_cast<std::size_t>(i)];
        layer.diffuseMap = resolveTexture(field("diffuseMap").empty() && i == 0 ? object.get("baseTex0") : field("diffuseMap"), directory);
        layer.normalMap = resolveTexture(field("normalMap"), directory);
        layer.specularMap = resolveTexture(field("specularMap"), directory);
        layer.detailMap = resolveTexture(field("detailMap"), directory);
        layer.diffuseColor = toColor(field("diffuseColor"), {});
        layer.specularColor = toColor(field("specular"), {});
        layer.specularPower = object.number("specularPower" + index, 8.0f);
        layer.pixelSpecular = object.flag("pixelSpecular" + index, false);
        layer.emissive = object.flag("emissive" + index, false);
        layer.glow = object.flag("glow" + index, false);
        layer.instanceColor = object.flag("instanceDiffuse" + index, false);
        const std::vector<float> scale = object.floats("detailScale" + index);
        layer.detailScale = scale.empty() ? 2.0f : scale[0];
        if (!layer.diffuseMap.empty())
            material->layerCount = i + 1;
    }
    material->translucent = object.flag("translucent", false);
    material->blend = blendModeOf(object.get("translucentBlendOp"));
    material->alphaTest = object.flag("alphaTest", false);
    material->alphaReference = object.number("alphaRef", 1.0f) / 255.0f;
    material->doubleSided = object.flag("doubleSided", false);
    material->castShadows = object.flag("castShadows", true);
    material->writeDepth = object.flag("translucentZWrite", false);
    material->cubemap = cubemapFaces(scripts, object.get("cubemap"));
    return material;
}

}

std::array<std::string, 6> cubemapFaces(const torque::Interpreter& scripts, const std::string& name)
{
    std::array<std::string, 6> faces;
    if (const torque::ObjectPointer cube = scripts.findObject(name)) {
        const std::string directory = directoryOf(cube->sourceFile);
        for (std::size_t face = 0; face < faces.size(); ++face)
            faces[face] = resolveTexture(cube->get("cubeFace" + std::to_string(face)), directory);
    }
    return faces;
}

std::string resolveTexture(const std::string& name, const std::string& directory)
{
    if (name.empty())
        return {};
    std::string relative = name;
    if (relative.compare(0, 2, "./") == 0)
        relative.erase(0, 2);
    for (const std::string& candidate : {directory + relative, relative, directory + relative.substr(relative.rfind('/') + 1)}) {
        const std::string found = withKnownExtension(candidate);
        if (!found.empty())
            return found;
    }
    return {};
}

Color4 toColor(const std::string& text, Color4 fallback)
{
    const std::vector<float> values = torque::toFloats(text);
    if (values.size() < 3)
        return fallback;
    return {values[0], values[1], values[2], values.size() > 3 ? values[3] : 1.0f};
}

void MaterialLibrary::loadScripts(torque::Interpreter& scripts, const std::string& directory)
{
    std::vector<std::string> pending{directory};
    while (!pending.empty()) {
        const std::string current = pending.back();
        pending.pop_back();
        std::vector<std::string> names = files::listDirectory(current);
        std::sort(names.begin(), names.end());
        for (const std::string& name : names) {
            if (name.empty() || name[0] == '.')
                continue;
            if (files::directoryExists(current + name))
                pending.push_back(current + name + "/");
            else if (torque::sameText(name, "materials.cs"))
                scripts.runFile(current + name);
        }
    }
    rebuild(scripts);
}

void MaterialLibrary::rebuild(const torque::Interpreter& scripts)
{
    materials_.clear();
    std::map<std::string, std::shared_ptr<const Material>> mapped;
    for (const torque::ObjectPointer& object : scripts.objectsOfClass("Material")) {
        const std::shared_ptr<const Material> material = buildMaterial(scripts, *object);
        materials_[torque::lowerCase(object->name())] = material;
        const std::string target = object->get("mapTo");
        if (!target.empty() && !torque::sameText(target, "unmapped_mat"))
            mapped[torque::lowerCase(target)] = material;
    }
    for (const auto& [name, material] : mapped)
        materials_[name] = material;
}

std::shared_ptr<const Material> MaterialLibrary::find(const std::string& name) const
{
    const auto found = materials_.find(torque::lowerCase(name));
    return found == materials_.end() ? nullptr : found->second;
}

}
