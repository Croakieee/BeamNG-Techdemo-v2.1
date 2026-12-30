#pragma once

#include "physics/vector3.h"

namespace beamng {

struct Quaternion {
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
    float w = 1.0f;
};

inline Vector3 rotateByInverse(const Quaternion& rotation, const Vector3& v)
{
    const Vector3 axis{-rotation.x, -rotation.y, -rotation.z};
    const Vector3 twist = cross(axis, v) * 2.0f;
    return (twist * rotation.w + cross(axis, twist)) + v;
}

}
