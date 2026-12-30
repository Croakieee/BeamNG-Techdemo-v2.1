#pragma once

#include "physics/beam_object.h"
#include "physics/matrix3.h"

#include <vector>

namespace beamng {

constexpr int kExternalCamera = -1;

struct CameraView {
    Vector3 position;
    Matrix3 rotation;
    float fov = 60.0f;
};

struct CameraInput {
    float yaw = 0.0f;
    float pitch = 0.0f;
    float yawRate = 0.0f;
    float pitchRate = 0.0f;
    float zoomRate = 0.0f;
};

class VehicleCamera {
public:
    explicit VehicleCamera(const BeamObject& object) : object_(object) {}

    void clear();
    void setExternal(Vector3 offset, float distance, float minimumDistance, float fov);
    bool addInternal(int node, float fov);
    int internalCount() const { return static_cast<int>(internals_.size()); }

    void setMode(int mode);
    int mode() const { return mode_; }
    void resetView();
    void zoom(float amount);
    void lookBack(bool enabled) { lookBack_ = enabled; }

    void update(const CameraInput& input, float frameTime);
    const CameraView& view() const { return view_; }
    const Matrix3& rotation() const { return view_.rotation; }

    float relaxation = 3.0f;

private:
    struct Internal {
        int node = kNoNode;
        float fov = 75.0f;
    };

    struct Angles {
        float yaw = 0.0f;
        float pitch = 0.0f;
        float distance = 0.0f;
    };

    bool frameNodesValid() const;
    Matrix3 frame() const;
    void updateExternal(float frameTime);
    void updateInternal();

    const BeamObject& object_;
    std::vector<Internal> internals_;
    std::vector<Angles> angles_ = std::vector<Angles>(1);
    int mode_ = kExternalCamera;
    Vector3 localOffset_;
    float defaultDistance_ = 6.0f;
    float minimumDistance_ = 1.5f;
    float externalFov_ = 60.0f;
    bool resetPending_ = true;
    bool lookBack_ = false;
    Vector3 trail_;
    Angles smoothed_;
    CameraView view_;
};

}
