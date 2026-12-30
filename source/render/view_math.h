#pragma once

#include "physics/matrix3.h"
#include "vehicle/prop.h"

#include <array>
#include <simd/simd.h>

namespace beamng {

struct Frustum {
    std::array<simd_float4, 6> planes;

    explicit Frustum(const simd_float4x4& matrix);
    bool contains(const Vector3& center, float radius) const;
};

simd_float3 toSimd(const Vector3& v);
simd_float4 toSimd4(const Vector3& v, float w);
simd_float4 toSimd4(const Color& color);
simd_float4x4 transformOf(const Matrix3& basis, const Vector3& position);
simd_float4x4 perspective(float verticalFov, float aspect, float nearClip, float farClip);
simd_float4x4 orthographic(float halfSize, float nearClip, float farClip);
simd_float4x4 viewFrom(const Matrix3& rotation, const Vector3& position);

}
