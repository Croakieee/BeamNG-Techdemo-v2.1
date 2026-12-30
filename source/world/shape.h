#pragma once

#include "vehicle/mesh_data.h"

#include <memory>
#include <string>
#include <vector>

namespace beamng {

struct ShapeDetail {
    float pixelSize = 0.0f;
    std::vector<std::shared_ptr<const MeshData>> meshes;
};

struct Shape {
    std::string path;
    std::vector<ShapeDetail> details;
    std::vector<std::shared_ptr<const MeshData>> collision;
    Vector3 center;
    float radius = 0.0f;
};

std::shared_ptr<const Shape> loadShape(const std::string& path);

}
