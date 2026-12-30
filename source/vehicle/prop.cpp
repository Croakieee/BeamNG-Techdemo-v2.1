#include "vehicle/prop.h"

#include "platform/log.h"

#include <cmath>
#include <utility>

namespace beamng {

namespace {

constexpr const char* kSpotLightName = "SPOTLIGHT";
constexpr float kUnset = std::numeric_limits<float>::max();
constexpr float kLightThreshold = 0.0001f;

Vector3 unitVector(const Vector3& v)
{
    return v * (1.0f / std::sqrt(dot(v, v)));
}

Matrix3 propRotation(const Vector3& normal, const Vector3& axisX, const Vector3& base, const Vector3& rotation)
{
    const Matrix3 orientation = orientationFrom(normal);
    const Vector3 up = orientation.columnZ;
    const float roll = std::atan2(dot(up, axisX), dot(up, normalized(cross(axisX, normal))));
    return orientation * rotationAroundY(base.y - roll) * rotationAroundZ(base.z) * rotationAroundX(base.x)
         * rotationAroundY(rotation.y) * rotationAroundZ(rotation.z) * rotationAroundX(rotation.x);
}

}

void SpotLight::setLightArgs(float inner, float outer, float brightnessValue, float rangeValue, Color colorValue,
                             Vector3 attenuationValue, bool shadows)
{
    innerAngle = inner;
    outerAngle = outer;
    brightness = brightnessValue;
    range = rangeValue;
    color = colorValue;
    attenuation = attenuationValue;
    castShadows = shadows;
}

void SpotLight::setLightArgs2(std::string flare, float flareSize, std::string cookie, std::string animation,
                              float period, float phase, int size, float softness)
{
    flareName = std::move(flare);
    flareScale = flareSize;
    cookieName = std::move(cookie);
    animationType = std::move(animation);
    animationPeriod = period;
    animationPhase = phase;
    textureSize = size;
    shadowSoftness = softness;
}

Prop::Prop(const BeamObject& object, int slot, std::string name, std::shared_ptr<const MeshData> mesh)
    : object_(object), slot_(slot), name_(std::move(name)), mesh_(std::move(mesh))
{
}

void Prop::initialize()
{
    if (name_ == kSpotLightName)
        light_ = std::make_unique<SpotLight>();
    else if (!mesh_)
        log::error("Error while initializing prop: unable to find rigid mesh: " + name_);

    initialized_ = (light_ || mesh_) && object_.hasNode(referenceNode) && object_.hasNode(nodeX) && object_.hasNode(nodeY);
    if (!initialized_)
        return;

    explicitBaseTranslation_ = baseTranslation.x != kUnset;
    if (explicitBaseTranslation_)
        return;
    const Vector3 origin = object_.node(referenceNode).position;
    Matrix3 frame;
    frame.columnX = object_.node(nodeX).position - origin;
    frame.columnY = object_.node(nodeY).position - origin;
    frame.columnZ = unitVector(cross(frame.columnY, frame.columnX));
    baseTranslation = inverse(frame) * ((mesh_ ? mesh_->pivot : Vector3{}) - origin);
}

void Prop::update()
{
    if (!initialized_)
        return;
    const Vector3 origin = object_.node(referenceNode).position;
    const Vector3 axisX = object_.node(nodeX).position - origin;
    const Vector3 axisY = object_.node(nodeY).position - origin;
    const Vector3 normal = unitVector(cross(axisY, axisX));
    const Vector3 directionX = unitVector(axisX);

    float x = baseTranslation.x + translation.x;
    float y = baseTranslation.y + translation.y;
    if (explicitBaseTranslation_) {
        x = baseTranslation.x / length(axisX) + translation.x;
        y = baseTranslation.y / length(axisY) + translation.y;
    }
    placement_.position = origin + normal * (baseTranslation.z + translation.z) + axisX * x + axisY * y;
    placement_.rotation = propRotation(normal, directionX, baseRotation.x == kUnset ? Vector3{} : baseRotation, rotation);
    if (light_) {
        light_->placement = placement_;
        light_->enabled = dataValue > kLightThreshold;
    }
}

}
