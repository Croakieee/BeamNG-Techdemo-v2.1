#include "physics/static_collision.h"

#include "physics/fast_math.h"

#include <algorithm>
#include <cmath>

namespace beamng {

float StaticCollision::Plane::distanceTo(const Vector3& point) const
{
    return ((direction.y * point.y + direction.x * point.x) + direction.z * point.z) - offset;
}

void StaticCollision::clear()
{
    triangles_.clear();
    bounds_.clear();
    build();
}

void StaticCollision::addTriangle(const Vector3& a, const Vector3& b, const Vector3& c)
{
    const Vector3 toB = b - a;
    const Vector3 toC = c - a;
    const Vector3 doubleAreaNormal = cross(toC, toB);
    const float inverseDoubleArea = 1.0f / length(doubleAreaNormal);

    Triangle triangle;
    triangle.surface.direction = doubleAreaNormal * inverseDoubleArea;
    triangle.edge1.direction = cross(toB, triangle.surface.direction) * inverseDoubleArea;
    triangle.edge2.direction = cross(triangle.surface.direction, toC) * inverseDoubleArea;
    triangle.surface.offset = triangle.surface.distanceTo(a);
    triangle.edge1.offset = triangle.edge1.distanceTo(a);
    triangle.edge2.offset = triangle.edge2.distanceTo(a);
    triangles_.push_back(triangle);

    Bounds bounds{a, a};
    bounds.include({b, b});
    bounds.include({c, c});
    bounds_.push_back(bounds);
}

void StaticCollision::build()
{
    tree_.build(bounds_);
}

StaticContact StaticCollision::test(const Vector3& position, float range) const
{
    thread_local std::vector<int> nearby;
    const Vector3 margin{range, range, range};
    tree_.query({position - margin, position + margin}, nearby);

    StaticContact contact;
    float above = range;
    float below = range;
    for (const int index : nearby) {
        const Triangle& triangle = triangles_[index];
        const float distance = triangle.surface.distanceTo(position);
        if (std::fabs(distance) >= minimum(above, below))
            continue;
        contact.nearSurface = true;

        const float side1 = triangle.edge1.distanceTo(position);
        const float side2 = triangle.edge2.distanceTo(position);
        if (side1 < 0.0f || side2 < 0.0f || side1 + side2 > 1.0f)
            continue;
        if (distance > 0.0f) {
            above = distance;
        } else {
            below = -distance;
            contact.normal = triangle.surface.direction;
        }
    }
    contact.touching = above > below;
    return contact;
}

}
