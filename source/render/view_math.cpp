#include "render/view_math.h"

#include <cmath>

namespace beamng {

Frustum::Frustum(const simd_float4x4& matrix)
{
    const simd_float4x4 rows = simd_transpose(matrix);
    planes = {rows.columns[3] + rows.columns[0], rows.columns[3] - rows.columns[0], rows.columns[3] + rows.columns[1],
              rows.columns[3] - rows.columns[1], rows.columns[2], rows.columns[3] - rows.columns[2]};
    for (simd_float4& plane : planes)
        plane = plane / simd_length(plane.xyz);
}

bool Frustum::contains(const Vector3& center, float radius) const
{
    const simd_float4 point = simd_make_float4(toSimd(center), 1.0f);
    for (const simd_float4& plane : planes) {
        if (simd_dot(plane, point) < -radius)
            return false;
    }
    return true;
}

simd_float3 toSimd(const Vector3& v)
{
    return simd_make_float3(v.x, v.y, v.z);
}

simd_float4 toSimd4(const Vector3& v, float w)
{
    return simd_make_float4(v.x, v.y, v.z, w);
}

simd_float4 toSimd4(const Color& color)
{
    return simd_make_float4(static_cast<float>(color.r), static_cast<float>(color.g), static_cast<float>(color.b), static_cast<float>(color.a)) / 255.0f;
}

simd_float4x4 transformOf(const Matrix3& basis, const Vector3& position)
{
    return simd_matrix(simd_make_float4(toSimd(basis.columnX), 0.0f), simd_make_float4(toSimd(basis.columnY), 0.0f),
                       simd_make_float4(toSimd(basis.columnZ), 0.0f), simd_make_float4(toSimd(position), 1.0f));
}

simd_float4x4 perspective(float verticalFov, float aspect, float nearClip, float farClip)
{
    const float scale = 1.0f / std::tan(verticalFov * 0.5f);
    const float depth = farClip / (farClip - nearClip);
    return simd_matrix(simd_make_float4(scale / aspect, 0.0f, 0.0f, 0.0f), simd_make_float4(0.0f, scale, 0.0f, 0.0f),
                       simd_make_float4(0.0f, 0.0f, depth, 1.0f), simd_make_float4(0.0f, 0.0f, -nearClip * depth, 0.0f));
}

simd_float4x4 orthographic(float halfSize, float nearClip, float farClip)
{
    const float depth = 1.0f / (farClip - nearClip);
    return simd_matrix(simd_make_float4(1.0f / halfSize, 0.0f, 0.0f, 0.0f), simd_make_float4(0.0f, 1.0f / halfSize, 0.0f, 0.0f),
                       simd_make_float4(0.0f, 0.0f, depth, 0.0f), simd_make_float4(0.0f, 0.0f, -nearClip * depth, 1.0f));
}

simd_float4x4 viewFrom(const Matrix3& rotation, const Vector3& position)
{
    const Matrix3 axes{rotation.columnX, rotation.columnZ, rotation.columnY};
    const Matrix3 inverted = transpose(axes);
    return transformOf(inverted, inverted * position * -1.0f);
}

}
