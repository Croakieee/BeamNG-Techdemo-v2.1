#pragma once

#include "physics/beam_object.h"
#include "vehicle/mesh_data.h"

#include <memory>
#include <string>
#include <vector>

namespace beamng {

class FlexMesh {
public:
    FlexMesh(const BeamObject& object, std::string name, std::shared_ptr<const MeshData> source);

    void addNodeBinding(int node) { boundNodes_.push_back(node); }
    void setInitialTransformation(Vector3 position, Vector3 rotation, Vector3 scale);
    void initialize();

    void deform(std::vector<Vertex>& vertices) const;
    void breakAroundBeam(int beamId);
    void restore();

    bool ready() const { return ready_; }
    const std::string& name() const { return name_; }
    const MeshData* source() const { return source_.get(); }
    const std::vector<std::uint32_t>& indices() const { return indices_; }
    bool indicesChanged() const { return indicesChanged_; }
    void markIndicesUploaded() { indicesChanged_ = false; }

private:
    struct Anchor {
        int reference = kNoNode;
        int nodeX = kNoNode;
        int nodeY = kNoNode;
        int nodeZ = kNoNode;
        Vector3 position;
        Vector3 normal;
        Vector3 tangent;

        bool holds(int node) const { return node == reference || node == nodeX || node == nodeY || node == nodeZ; }
        int count(int node) const { return (reference == node) + (nodeX == node) + (nodeY == node) + (nodeZ == node); }
    };

    bool anchorVertex(const Vertex& vertex, Anchor& anchor) const;
    Matrix3 frameOf(const Anchor& anchor) const;

    const BeamObject& object_;
    std::string name_;
    std::shared_ptr<const MeshData> source_;
    std::vector<Vertex> restVertices_;
    std::vector<std::uint32_t> indices_;
    std::vector<int> boundNodes_;
    std::vector<Anchor> anchors_;
    bool ready_ = false;
    bool indicesChanged_ = true;
};

}
