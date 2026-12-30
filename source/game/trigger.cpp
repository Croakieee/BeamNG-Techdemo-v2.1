#include "game/trigger.h"

#include <array>
#include <cmath>
#include <cstdio>

namespace beamng {

namespace {

constexpr float kDegrees = 3.1415927f / 180.0f;
constexpr float kMinimumForce = 0.01f;

std::array<Vector3, 8> cornersOf(const Bounds& bounds)
{
    std::array<Vector3, 8> corners;
    for (std::size_t i = 0; i < corners.size(); ++i) {
        corners[i] = {(i & 1) != 0 ? bounds.maximum.x : bounds.minimum.x, (i & 2) != 0 ? bounds.maximum.y : bounds.minimum.y,
                      (i & 4) != 0 ? bounds.maximum.z : bounds.minimum.z};
    }
    return corners;
}

float modeOrNumber(const std::string& value, const char* first, const char* second, float fallback)
{
    if (torque::sameText(value, first))
        return 0.0f;
    if (torque::sameText(value, second))
        return 1.0f;
    return value.empty() ? fallback : static_cast<float>(torque::toNumber(value));
}

}

Trigger::Trigger(const torque::SimObject& object)
    : id_(object.id()), name_(object.name()), function_(object.get("luaFunction", "onBeamNGTrigger"))
{
    shape_ = modeOrNumber(object.get("TriggerType"), "Sphere", "Box", 0.0f) == 0.0f ? Shape::Sphere : Shape::Box;
    mode_ = modeOrNumber(object.get("TriggerMode"), "Contains", "Overlaps", 0.0f) == 0.0f ? Mode::Contains : Mode::Overlaps;
    position_ = object.vector("position", {});
    scale_ = object.vector("scale", {1.0f, 1.0f, 1.0f});
    const std::vector<float> rotation = object.floats("rotation");
    if (rotation.size() >= 4 && rotation[3] != 0.0f)
        rotation_ = rotationAround(normalized({rotation[0], rotation[1], rotation[2]}), -rotation[3] * kDegrees);
    force_ = object.number("force", 0.0f);
    ticking_ = object.flag("ticking", false);
    tickPeriod_ = object.number("tickPeriod", 100.0f) * 0.001f;
}

bool Trigger::holdsInSphere(const Bounds& bounds) const
{
    const float radius = std::fmax(scale_.x, std::fmax(scale_.y, scale_.z)) * 0.5f;
    if (mode_ == Mode::Overlaps) {
        const Vector3 center = (bounds.minimum + bounds.maximum) * 0.5f;
        const float size = length(bounds.maximum - bounds.minimum) * 0.5f;
        return length(center - position_) + size < radius;
    }
    for (const Vector3& corner : cornersOf(bounds)) {
        if (length(corner - position_) > radius)
            return false;
    }
    return true;
}

bool Trigger::holdsInBox(const Bounds& bounds) const
{
    const Matrix3 toLocal = transpose(rotation_);
    const Vector3 half = scale_ * 0.5f;
    Bounds local{{1.0e9f, 1.0e9f, 1.0e9f}, {-1.0e9f, -1.0e9f, -1.0e9f}};
    for (const Vector3& corner : cornersOf(bounds)) {
        const Vector3 point = toLocal * (corner - position_);
        local.include({point, point});
    }
    if (mode_ == Mode::Overlaps)
        return local.overlaps({half * -1.0f, half});
    return local.minimum.x >= -half.x && local.minimum.y >= -half.y && local.minimum.z >= -half.z
        && local.maximum.x <= half.x && local.maximum.y <= half.y && local.maximum.z <= half.z;
}

bool Trigger::holds(const Bounds& bounds) const
{
    return shape_ == Shape::Sphere ? holdsInSphere(bounds) : holdsInBox(bounds);
}

void Trigger::report(BeamEngine& engine, const Vehicle& vehicle, const char* event) const
{
    char force[128] = "";
    if (std::fabs(force_) > kMinimumForce) {
        const Vector3 push = rotation_ * Vector3{0.0f, -force_, 0.0f};
        std::snprintf(force, sizeof force, ", forceVector = float3(%f, %f, %f)", static_cast<double>(push.x),
                      static_cast<double>(push.y), static_cast<double>(push.z));
    }
    const std::string slot = std::to_string(vehicle.slot());
    engine.queueLuaCommand(function_ + "({event = '" + event + "', trigger = 'BeamNGTrigger', triggerID = " + std::to_string(id_)
                           + ", triggerName = '" + name_ + "', subject = 'BeamNGVehicle', subjectPID = " + slot + ", subjectID = " + slot
                           + ", subjectName = '" + vehicle.name + "'" + force + "})");
}

void Trigger::update(BeamEngine& engine, float frameTime)
{
    untilTick_ -= frameTime;
    const bool tick = ticking_ && untilTick_ <= 0.0f;
    if (tick)
        untilTick_ = tickPeriod_;
    for (int slot = 0; slot < engine.slotCount(); ++slot) {
        const Vehicle& vehicle = *engine.vehicle(slot);
        const Bounds& local = vehicle.body().bounds();
        const Vector3& origin = vehicle.body().origin();
        const bool within = holds({local.minimum + origin, local.maximum + origin});
        if (within && inside_.insert(vehicle.number()).second)
            report(engine, vehicle, "enter");
        else if (!within && inside_.erase(vehicle.number()) != 0)
            report(engine, vehicle, "exit");
        else if (within && tick)
            report(engine, vehicle, "tick");
    }
}

}
