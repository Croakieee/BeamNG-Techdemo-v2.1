#pragma once

#include "physics/matrix3.h"

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace beamng {

struct Vertex {
    Vector3 position;
    Vector3 normal;
    Vector3 tangent;
    float handedness = 1.0f;
    float u = 0.0f;
    float v = 0.0f;
    float u2 = 0.0f;
    float v2 = 0.0f;
    std::uint32_t color = 0xffffffffu;
};

struct MeshSection {
    std::string material;
    std::uint32_t firstIndex = 0;
    std::uint32_t indexCount = 0;
};

struct MeshData {
    std::string name;
    std::vector<Vertex> vertices;
    std::vector<std::uint32_t> indices;
    std::vector<MeshSection> sections;
    Vector3 pivot;
    Matrix3 pivotRotation;
    bool collision = false;
};

class MeshLibrary {
public:
    virtual ~MeshLibrary() = default;
    virtual std::shared_ptr<const MeshData> findMesh(const std::string& name) = 0;
    virtual std::vector<std::string> meshNames() = 0;
};

}
