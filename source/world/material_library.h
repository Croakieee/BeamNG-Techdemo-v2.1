#pragma once

#include "torque/interpreter.h"

#include <array>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace beamng {

struct Color4 {
    float r = 1.0f;
    float g = 1.0f;
    float b = 1.0f;
    float a = 1.0f;
};

constexpr int kMaxMaterialLayers = 4;

struct MaterialLayer {
    std::string diffuseMap;
    std::string normalMap;
    std::string specularMap;
    std::string detailMap;
    Color4 diffuseColor;
    Color4 specularColor;
    float specularPower = 8.0f;
    float detailScale = 2.0f;
    bool pixelSpecular = false;
    bool emissive = false;
    bool glow = false;
    bool instanceColor = false;
};

enum class BlendMode { None, Mix, Add, AddAlpha, Subtract, Multiply };

struct Material {
    std::string name;
    std::array<MaterialLayer, kMaxMaterialLayers> layers;
    int layerCount = 1;
    std::array<std::string, 6> cubemap;
    bool translucent = false;
    BlendMode blend = BlendMode::Mix;
    bool alphaTest = false;
    float alphaReference = 0.0f;
    bool doubleSided = false;
    bool castShadows = true;
    bool writeDepth = false;

    bool blended() const { return translucent && blend != BlendMode::None; }
    bool reflective() const { return !cubemap[0].empty(); }
};

class MaterialLibrary {
public:
    void loadScripts(torque::Interpreter& scripts, const std::string& directory);
    std::shared_ptr<const Material> find(const std::string& name) const;

private:
    void rebuild(const torque::Interpreter& scripts);

    std::map<std::string, std::shared_ptr<const Material>> materials_;
};

std::string resolveTexture(const std::string& name, const std::string& directory);
Color4 toColor(const std::string& text, Color4 fallback);
std::array<std::string, 6> cubemapFaces(const torque::Interpreter& scripts, const std::string& name);

}
