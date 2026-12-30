#pragma once

#include "physics/vector3.h"

namespace beamng {

struct Matrix3 {
    Vector3 columnX{1.0f, 0.0f, 0.0f};
    Vector3 columnY{0.0f, 1.0f, 0.0f};
    Vector3 columnZ{0.0f, 0.0f, 1.0f};
};

inline Vector3 operator*(const Matrix3& m, const Vector3& v)
{
    return (m.columnX * v.x + m.columnY * v.y) + m.columnZ * v.z;
}

inline Matrix3 operator*(const Matrix3& a, const Matrix3& b)
{
    return {a * b.columnX, a * b.columnY, a * b.columnZ};
}

inline float determinant(const Matrix3& m)
{
    return dot(m.columnX, cross(m.columnY, m.columnZ));
}

inline Matrix3 transpose(const Matrix3& m)
{
    return {{m.columnX.x, m.columnY.x, m.columnZ.x},
            {m.columnX.y, m.columnY.y, m.columnZ.y},
            {m.columnX.z, m.columnY.z, m.columnZ.z}};
}

inline Matrix3 inverse(const Matrix3& m)
{
    const float scale = 1.0f / determinant(m);
    return transpose({cross(m.columnY, m.columnZ) * scale, cross(m.columnZ, m.columnX) * scale, cross(m.columnX, m.columnY) * scale});
}

inline Matrix3 rotationFromEuler(const Vector3& angles)
{
    const float sx = std::sin(angles.x), cx = std::cos(angles.x);
    const float sy = std::sin(angles.y), cy = std::cos(angles.y);
    const float sz = std::sin(angles.z), cz = std::cos(angles.z);
    return {{cy * cz - sx * sy * sz, -cx * sz, sy * cz + sx * cy * sz},
            {cy * sz + sx * sy * cz, cx * cz, sy * sz - sx * cy * cz},
            {-cx * sy, sx, cx * cy}};
}

inline Matrix3 rotationAround(const Vector3& axis, float angle)
{
    const float s = std::sin(angle);
    const float c = std::cos(angle);
    const auto turn = [&](const Vector3& v) { return v * c + cross(axis, v) * s + axis * (dot(axis, v) * (1.0f - c)); };
    return {turn({1.0f, 0.0f, 0.0f}), turn({0.0f, 1.0f, 0.0f}), turn({0.0f, 0.0f, 1.0f})};
}

inline Matrix3 rotationAroundX(float angle) { return rotationAround({1.0f, 0.0f, 0.0f}, angle); }
inline Matrix3 rotationAroundY(float angle) { return rotationAround({0.0f, 1.0f, 0.0f}, angle); }
inline Matrix3 rotationAroundZ(float angle) { return rotationAround({0.0f, 0.0f, 1.0f}, angle); }

inline Vector3 normalized(const Vector3& v)
{
    const float size = length(v);
    return size > 0.0f ? v * (1.0f / size) : v;
}

inline Matrix3 orientationFrom(const Vector3& direction)
{
    Vector3 side = cross(direction, {0.0f, 0.0f, 1.0f});
    if (length(side) == 0.0f)
        side = {0.0f, -1.0f, 0.0f};
    side = normalized(side);
    return {side, direction, cross(side, direction)};
}

}
