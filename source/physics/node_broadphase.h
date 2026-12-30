#pragma once

#include "physics/vector3.h"

#include <vector>

namespace beamng {

struct NodeReference {
    int object = 0;
    int node = 0;
};

class NodeBroadphase {
public:
    void clear();
    void add(const NodeReference& reference, const Vector3& worldPosition);
    void build();
    void query(const Vector3& a, const Vector3& b, const Vector3& c, float margin, std::vector<NodeReference>& found) const;

private:
    void chooseAxis();
    void sortAlongAxis();

    std::vector<NodeReference> references_;
    std::vector<Vector3> positions_;
    std::vector<int> order_;
    std::vector<Vector3> sorted_;
    bool alongX_ = false;
};

}
