#pragma once

#include <cmath>

struct simd_float2 {
    float x, y;
};

struct simd_float3 {
    float x, y, z;
};

struct alignas(16) simd_float4 {
    union {
        struct {
            float x, y, z, w;
        };
        simd_float2 xy;
        simd_float3 xyz;
        float values[4];
    };

    float& operator[](int index) { return values[index]; }
    float operator[](int index) const { return values[index]; }
};

struct simd_float4x4 {
    simd_float4 columns[4];
};

inline simd_float2 simd_make_float2(float x, float y)
{
    return {x, y};
}

inline simd_float3 simd_make_float3(float x, float y, float z)
{
    return {x, y, z};
}

inline simd_float4 simd_make_float4(float x, float y, float z, float w)
{
    simd_float4 result{};
    result.x = x;
    result.y = y;
    result.z = z;
    result.w = w;
    return result;
}

inline simd_float4 simd_make_float4(const simd_float3& v, float w)
{
    return simd_make_float4(v.x, v.y, v.z, w);
}

inline simd_float4 simd_make_float4(const simd_float2& a, const simd_float2& b)
{
    return simd_make_float4(a.x, a.y, b.x, b.y);
}

inline simd_float4 simd_make_float4(const simd_float2& a, float z, float w)
{
    return simd_make_float4(a.x, a.y, z, w);
}

inline simd_float3 operator+(const simd_float3& a, const simd_float3& b)
{
    return {a.x + b.x, a.y + b.y, a.z + b.z};
}

inline simd_float3 operator-(const simd_float3& a, const simd_float3& b)
{
    return {a.x - b.x, a.y - b.y, a.z - b.z};
}

inline simd_float3 operator*(const simd_float3& a, float scale)
{
    return {a.x * scale, a.y * scale, a.z * scale};
}

inline simd_float4 operator+(const simd_float4& a, const simd_float4& b)
{
    return simd_make_float4(a.x + b.x, a.y + b.y, a.z + b.z, a.w + b.w);
}

inline simd_float4 operator-(const simd_float4& a, const simd_float4& b)
{
    return simd_make_float4(a.x - b.x, a.y - b.y, a.z - b.z, a.w - b.w);
}

inline simd_float4 operator*(const simd_float4& a, const simd_float4& b)
{
    return simd_make_float4(a.x * b.x, a.y * b.y, a.z * b.z, a.w * b.w);
}

inline simd_float4 operator*(const simd_float4& a, float scale)
{
    return simd_make_float4(a.x * scale, a.y * scale, a.z * scale, a.w * scale);
}

inline simd_float4 operator*(float scale, const simd_float4& a)
{
    return a * scale;
}

inline simd_float4 operator/(const simd_float4& a, float divisor)
{
    return a * (1.0f / divisor);
}

inline float simd_dot(const simd_float3& a, const simd_float3& b)
{
    return a.x * b.x + a.y * b.y + a.z * b.z;
}

inline float simd_dot(const simd_float4& a, const simd_float4& b)
{
    return a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w;
}

inline float simd_length(const simd_float3& v)
{
    return std::sqrt(simd_dot(v, v));
}

inline float simd_distance_squared(const simd_float3& a, const simd_float3& b)
{
    return simd_dot(a - b, a - b);
}

inline simd_float4x4 simd_matrix(const simd_float4& a, const simd_float4& b, const simd_float4& c, const simd_float4& d)
{
    return {{a, b, c, d}};
}

inline const simd_float4x4 matrix_identity_float4x4 = simd_matrix(simd_make_float4(1.0f, 0.0f, 0.0f, 0.0f), simd_make_float4(0.0f, 1.0f, 0.0f, 0.0f),
                                                                  simd_make_float4(0.0f, 0.0f, 1.0f, 0.0f), simd_make_float4(0.0f, 0.0f, 0.0f, 1.0f));

inline simd_float4 simd_mul(const simd_float4x4& m, const simd_float4& v)
{
    return m.columns[0] * v.x + m.columns[1] * v.y + m.columns[2] * v.z + m.columns[3] * v.w;
}

inline simd_float4x4 simd_mul(const simd_float4x4& a, const simd_float4x4& b)
{
    return simd_matrix(simd_mul(a, b.columns[0]), simd_mul(a, b.columns[1]), simd_mul(a, b.columns[2]), simd_mul(a, b.columns[3]));
}

inline simd_float4x4 simd_transpose(const simd_float4x4& m)
{
    simd_float4x4 result{};
    for (int row = 0; row < 4; ++row) {
        for (int column = 0; column < 4; ++column)
            result.columns[row][column] = m.columns[column][row];
    }
    return result;
}

inline simd_float4x4 simd_inverse(const simd_float4x4& m)
{
    double work[4][8] = {};
    for (int row = 0; row < 4; ++row) {
        for (int column = 0; column < 4; ++column)
            work[row][column] = m.columns[column][row];
        work[row][4 + row] = 1.0;
    }
    for (int pivot = 0; pivot < 4; ++pivot) {
        int best = pivot;
        for (int row = pivot + 1; row < 4; ++row) {
            if (std::fabs(work[row][pivot]) > std::fabs(work[best][pivot]))
                best = row;
        }
        for (int column = 0; column < 8; ++column) {
            const double swapped = work[pivot][column];
            work[pivot][column] = work[best][column];
            work[best][column] = swapped;
        }
        const double scale = 1.0 / work[pivot][pivot];
        for (double& value : work[pivot])
            value *= scale;
        for (int row = 0; row < 4; ++row) {
            const double factor = row == pivot ? 0.0 : work[row][pivot];
            for (int column = 0; column < 8; ++column)
                work[row][column] -= factor * work[pivot][column];
        }
    }
    simd_float4x4 result{};
    for (int row = 0; row < 4; ++row) {
        for (int column = 0; column < 4; ++column)
            result.columns[column][row] = static_cast<float>(work[row][4 + column]);
    }
    return result;
}
