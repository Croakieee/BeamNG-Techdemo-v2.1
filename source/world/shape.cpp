#include "world/shape.h"

#include "resources/collada.h"
#include "torque/sim_object.h"

#include <algorithm>
#include <cctype>
#include <cmath>

namespace beamng {

namespace {

bool isCollisionMesh(const std::string& name)
{
    const std::string lower = torque::lowerCase(name);
    return lower.compare(0, 3, "col") == 0 || lower.compare(0, 3, "los") == 0;
}

float detailSizeOf(const std::string& name)
{
    std::size_t start = name.size();
    while (start > 0 && std::isdigit(static_cast<unsigned char>(name[start - 1])))
        --start;
    return start == name.size() ? 1.0f : static_cast<float>(torque::toNumber(name.substr(start)));
}

void measure(Shape& shape)
{
    Vector3 low{1.0e9f, 1.0e9f, 1.0e9f};
    Vector3 high{-1.0e9f, -1.0e9f, -1.0e9f};
    for (const ShapeDetail& detail : shape.details) {
        for (const auto& mesh : detail.meshes) {
            for (const Vertex& vertex : mesh->vertices) {
                low = {std::fmin(low.x, vertex.position.x), std::fmin(low.y, vertex.position.y), std::fmin(low.z, vertex.position.z)};
                high = {std::fmax(high.x, vertex.position.x), std::fmax(high.y, vertex.position.y), std::fmax(high.z, vertex.position.z)};
            }
        }
    }
    if (low.x > high.x)
        return;
    shape.center = (low + high) * 0.5f;
    shape.radius = length(high - low) * 0.5f;
}

}

std::shared_ptr<const Shape> loadShape(const std::string& path)
{
    auto shape = std::make_shared<Shape>();
    shape->path = path;
    for (MeshData& source : loadCollada(path)) {
        const auto mesh = std::make_shared<const MeshData>(std::move(source));
        if (isCollisionMesh(mesh->name)) {
            shape->collision.push_back(mesh);
            continue;
        }
        if (mesh->name == "Untitled")
            continue;
        const float size = detailSizeOf(mesh->name);
        const auto detail = std::find_if(shape->details.begin(), shape->details.end(), [&](const ShapeDetail& d) { return d.pixelSize == size; });
        if (detail != shape->details.end())
            detail->meshes.push_back(mesh);
        else
            shape->details.push_back({size, {mesh}});
    }
    std::sort(shape->details.begin(), shape->details.end(), [](const ShapeDetail& a, const ShapeDetail& b) { return a.pixelSize > b.pixelSize; });
    measure(*shape);
    return shape;
}

}
