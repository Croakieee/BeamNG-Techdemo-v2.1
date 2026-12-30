#include "vehicle/vehicle_camera.h"

#include <algorithm>
#include <cmath>

namespace beamng {

namespace {

constexpr float kPi = 3.1415927f;
constexpr float kDegrees = kPi / 180.0f;
constexpr int kMaxInternalCameras = 10;
constexpr float kMaxPitch = 85.0f;
constexpr float kDefaultPitch = -17.0f;
constexpr float kMouseSpeed = 10.0f;
constexpr float kRateSpeed = 1000.0f;
constexpr float kSmoothingFrames = 4.0f;

float yawOf(const Vector3& direction)
{
    return std::atan2(direction.x, -direction.y);
}

float pitchOf(const Vector3& direction)
{
    return std::asin(std::clamp(direction.z, -1.0f, 1.0f));
}

float wrapAngle(float angle)
{
    return std::remainder(angle, 2.0f * kPi);
}

}

void VehicleCamera::clear()
{
    internals_.clear();
    angles_.resize(1);
    localOffset_ = {};
}

bool VehicleCamera::frameNodesValid() const
{
    const ReferenceNodes& nodes = object_.referenceNodes();
    return object_.hasNode(nodes.reference) && object_.hasNode(nodes.left) && object_.hasNode(nodes.back);
}

Matrix3 VehicleCamera::frame() const
{
    const ReferenceNodes& nodes = object_.referenceNodes();
    const Vector3 origin = object_.node(nodes.reference).position;
    const Vector3 left = object_.node(nodes.left).position - origin;
    const Vector3 back = object_.node(nodes.back).position - origin;
    return {left, back, normalized(cross(left, back))};
}

void VehicleCamera::setExternal(Vector3 offset, float distance, float minimumDistance, float fov)
{
    if (frameNodesValid())
        localOffset_ = inverse(frame()) * offset;
    defaultDistance_ = distance;
    minimumDistance_ = minimumDistance;
    externalFov_ = fov;
    resetView();
}

bool VehicleCamera::addInternal(int node, float fov)
{
    if (internalCount() >= kMaxInternalCameras)
        return false;
    internals_.push_back({node, fov});
    angles_.emplace_back();
    return true;
}

void VehicleCamera::setMode(int mode)
{
    mode_ = mode < kExternalCamera || mode >= internalCount() ? kExternalCamera : mode;
    if (mode_ == kExternalCamera)
        resetView();
}

void VehicleCamera::resetView()
{
    angles_[static_cast<std::size_t>(mode_ + 1)] = {};
    if (mode_ == kExternalCamera) {
        angles_[0] = {0.0f, kDefaultPitch, defaultDistance_};
        resetPending_ = true;
    }
}

void VehicleCamera::zoom(float amount)
{
    angles_[0].distance = std::max(angles_[0].distance + amount, minimumDistance_);
}

void VehicleCamera::update(const CameraInput& input, float frameTime)
{
    if (mode_ >= internalCount())
        setMode(kExternalCamera);
    Angles& angles = angles_[static_cast<std::size_t>(mode_ + 1)];
    angles.pitch -= input.pitchRate * frameTime * kRateSpeed + input.pitch * kMouseSpeed;
    angles.yaw += input.yawRate * frameTime * kRateSpeed + input.yaw * kMouseSpeed;
    angles.pitch = std::clamp(angles.pitch, -kMaxPitch, kMaxPitch);
    angles.distance = std::max(angles.distance + input.zoomRate * frameTime * kRateSpeed, minimumDistance_);

    if (!frameNodesValid())
        return;
    if (mode_ == kExternalCamera)
        updateExternal(std::max(frameTime, 0.0001f));
    else
        updateInternal();
}

void VehicleCamera::updateExternal(float frameTime)
{
    const ReferenceNodes& nodes = object_.referenceNodes();
    const Vector3 reference = object_.node(nodes.reference).worldPosition;
    const Vector3 back = object_.node(nodes.back).worldPosition;
    const Vector3 center = reference + frame() * localOffset_;

    const Vector3 previousTrail = trail_;
    if (resetPending_)
        trail_ = center - (reference - back);
    const Vector3 direction = normalized(center - trail_);
    trail_ = center + normalized(trail_ - center) * relaxation;

    const float baseYaw = -yawOf(direction);
    const float basePitch = -pitchOf(direction);
    if (resetPending_) {
        const Vector3 oldDirection = normalized(center - previousTrail);
        smoothed_.yaw = wrapAngle(smoothed_.yaw - yawOf(oldDirection) - baseYaw);
        smoothed_.pitch = wrapAngle(smoothed_.pitch - pitchOf(oldDirection) - basePitch);
        resetPending_ = false;
    }

    const float history = 1.0f / (frameTime * kSmoothingFrames);
    const float gain = 1.0f / (history + 1.0f);
    const Angles& target = angles_[0];
    const float yaw = (target.yaw + (lookBack_ ? 180.0f : 0.0f)) * kDegrees;
    smoothed_.yaw = gain * (history * smoothed_.yaw + yaw);
    smoothed_.pitch = gain * (history * smoothed_.pitch - target.pitch * kDegrees);
    smoothed_.distance = gain * (history * smoothed_.distance + target.distance);

    const float totalYaw = baseYaw + smoothed_.yaw;
    const float totalPitch = basePitch + smoothed_.pitch;
    const Vector3 offset{std::sin(totalYaw) * std::cos(totalPitch), std::cos(totalYaw) * std::cos(totalPitch), std::sin(totalPitch)};
    view_.position = center + offset * smoothed_.distance;
    view_.rotation = orientationFrom(normalized(center - view_.position));
    view_.fov = externalFov_;
}

void VehicleCamera::updateInternal()
{
    const Internal& camera = internals_[static_cast<std::size_t>(mode_)];
    if (!object_.hasNode(camera.node))
        return;
    const ReferenceNodes& nodes = object_.referenceNodes();
    const Vector3 reference = object_.node(nodes.reference).position;
    const Vector3 forward = normalized(reference - object_.node(nodes.back).position);
    const Vector3 right = normalized(reference - object_.node(nodes.left).position);
    const Vector3 up = normalized(cross(right, forward));

    const Matrix3 orientation = orientationFrom(forward);
    const float roll = std::atan2(dot(orientation.columnZ, right), dot(orientation.columnZ, up));
    const Angles& angles = angles_[static_cast<std::size_t>(mode_ + 1)];
    const float yaw = angles.yaw + (lookBack_ ? 180.0f : 0.0f);
    view_.position = object_.node(camera.node).worldPosition;
    view_.rotation = orientation * rotationAroundY(-roll) * rotationAroundZ(-yaw * kDegrees) * rotationAroundX(angles.pitch * kDegrees);
    view_.fov = camera.fov;
}

}
