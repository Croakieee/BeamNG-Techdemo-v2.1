#pragma once

#include "physics/vector3.h"

#include <vector>

namespace beamng {

struct Bounds {
    Vector3 minimum;
    Vector3 maximum;

    void include(const Bounds& other);
    bool overlaps(const Bounds& other) const;
};

class SpatialTree {
public:
    void build(const std::vector<Bounds>& items);
    void query(const Bounds& area, std::vector<int>& found) const;

private:
    struct Branch {
        Bounds bounds;
        int first = 0;
        int count = 0;
        int left = -1;
        int right = -1;
    };

    int split(const std::vector<Bounds>& items, int first, int count);

    std::vector<Bounds> bounds_;
    std::vector<int> order_;
    std::vector<Branch> branches_;
};

}
