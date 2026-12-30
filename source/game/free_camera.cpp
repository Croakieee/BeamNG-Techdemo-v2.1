#include "game/free_camera.h"

#include <algorithm>
#include <cmath>

namespace beamng {

namespace {

constexpr float kFlySpeed = 25.0f;
constexpr float kMaxPitch = 1.5f;
constexpr float kFieldOfView = 65.0f;

}

void FreeCamera::startFrom(const CameraView& view)
{
    view_ = view;
    view_.fov = kFieldOfView;
    const Vector3 forward = view.rotation.columnY;
    yaw_ = std::atan2(forward.x, forward.y);
    pitch_ = std::asin(std::clamp(forward.z, -1.0f, 1.0f));
}

void FreeCamera::update(const CameraInput& look, const FlyInput& move, float frameTime)
{
    yaw_ += look.yaw + look.yawRate * frameTime * 10.0f;
    pitch_ = std::clamp(pitch_ - look.pitch - look.pitchRate * frameTime * 10.0f, -kMaxPitch, kMaxPitch);
    const Vector3 forward{std::sin(yaw_) * std::cos(pitch_), std::cos(yaw_) * std::cos(pitch_), std::sin(pitch_)};
    view_.rotation = orientationFrom(forward);
    const Vector3 step = view_.rotation * Vector3{move.right, move.forward, move.up};
    view_.position = view_.position + step * (kFlySpeed * frameTime);
}

}
