#pragma once

#include "physics/beam_object.h"
#include "vehicle/mesh_data.h"

#include <limits>
#include <memory>
#include <string>

namespace beamng {

struct Color {
    int r = 0;
    int g = 0;
    int b = 0;
    int a = 255;
};

struct PlacedFrame {
    Vector3 position;
    Matrix3 rotation;
};

struct SpotLight {
    float innerAngle = 40.0f;
    float outerAngle = 45.0f;
    float brightness = 1.0f;
    float range = 10.0f;
    Color color{255, 255, 255, 255};
    Vector3 attenuation{0.0f, 1.0f, 1.0f};
    bool castShadows = false;
    std::string flareName;
    float flareScale = 1.0f;
    std::string cookieName;
    std::string animationType;
    float animationPeriod = 1.0f;
    float animationPhase = 1.0f;
    int textureSize = 256;
    float shadowSoftness = 1.0f;
    bool enabled = false;
    PlacedFrame placement;

    void setLightArgs(float inner, float outer, float brightnessValue, float rangeValue, Color colorValue,
                      Vector3 attenuationValue, bool shadows);
    void setLightArgs2(std::string flare, float flareSize, std::string cookie, std::string animation, float period,
                       float phase, int size, float softness);
};

class Prop {
public:
    Prop(const BeamObject& object, int slot, std::string name, std::shared_ptr<const MeshData> mesh);

    void initialize();
    void update();

    const std::string& name() const { return name_; }
    const MeshData* mesh() const { return mesh_.get(); }
    const std::shared_ptr<const MeshData>& meshPointer() const { return mesh_; }
    SpotLight* light() const { return light_.get(); }
    int slot() const { return slot_; }
    const PlacedFrame& placement() const { return placement_; }

    int referenceNode = 0;
    int nodeX = 0;
    int nodeY = 0;
    Vector3 baseTranslation{std::numeric_limits<float>::max(), std::numeric_limits<float>::max(), std::numeric_limits<float>::max()};
    Vector3 translation;
    Vector3 baseRotation{std::numeric_limits<float>::max(), std::numeric_limits<float>::max(), std::numeric_limits<float>::max()};
    Vector3 rotation;
    float dataValue = 0.0f;

private:
    const BeamObject& object_;
    int slot_ = 0;
    std::string name_;
    std::shared_ptr<const MeshData> mesh_;
    std::unique_ptr<SpotLight> light_;
    bool explicitBaseTranslation_ = false;
    bool initialized_ = false;
    PlacedFrame placement_;
};

}
