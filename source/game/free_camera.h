#pragma once

#include "vehicle/vehicle_camera.h"

namespace beamng {

struct FlyInput {
    float right = 0.0f;
    float forward = 0.0f;
    float up = 0.0f;
};

class FreeCamera {
public:
    void startFrom(const CameraView& view);
    void update(const CameraInput& look, const FlyInput& move, float frameTime);
    const CameraView& view() const { return view_; }

private:
    float yaw_ = 0.0f;
    float pitch_ = 0.0f;
    CameraView view_;
};

}
