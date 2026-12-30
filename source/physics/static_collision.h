#pragma once

#include "physics/spatial_tree.h"

#include <vector>

namespace beamng {

struct StaticContact {
    bool touching = false;
    bool nearSurface = false;
    Vector3 normal;
};

class StaticCollision {
public:
    void clear();
    void addTriangle(const Vector3& a, const Vector3& b, const Vector3& c);
    void build();

    StaticContact test(const Vector3& position, float range) const;

private:
    struct Plane {
        Vector3 direction;
        float offset = 0.0f;

        float distanceTo(const Vector3& point) const;
    };

    struct Triangle {
        Plane surface;
        Plane edge1;
        Plane edge2;
    };

    std::vector<Triangle> triangles_;
    std::vector<Bounds> bounds_;
    SpatialTree tree_;
};

}
