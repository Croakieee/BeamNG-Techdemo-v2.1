#include "vehicle/flex_mesh.h"

#include "platform/log.h"

#include <cmath>
#include <limits>
#include <utility>

namespace beamng {

namespace {

constexpr float kMaxAxisCosine = 0.906f;
constexpr float kMinPlaneCosine = 0.423f;

Vector3 unitVector(const Vector3& v)
{
    return v * (1.0f / std::sqrt(dot(v, v)));
}

}

FlexMesh::FlexMesh(const BeamObject& object, std::string name, std::shared_ptr<const MeshData> source)
    : object_(object), name_(std::move(name)), source_(std::move(source))
{
    if (source_) {
        restVertices_ = source_->vertices;
        indices_ = source_->indices;
    }
}

void FlexMesh::setInitialTransformation(Vector3 position, Vector3 rotation, Vector3 scale)
{
    if (!source_)
        return;
    const Matrix3 turn = rotationFromEuler(rotation);
    const Matrix3 toNode = transpose(source_->pivotRotation);
    const auto scaled = [&](const Vector3& v) { return Vector3{v.x * scale.x, v.y * scale.y, v.z * scale.z}; };
    restVertices_ = source_->vertices;
    for (Vertex& vertex : restVertices_) {
        vertex.position = turn * scaled(toNode * (vertex.position - source_->pivot)) + position;
        vertex.normal = turn * scaled(toNode * vertex.normal);
        vertex.tangent = turn * scaled(toNode * vertex.tangent);
    }
}

bool FlexMesh::anchorVertex(const Vertex& vertex, Anchor& anchor) const
{
    const auto distanceTo = [&](int node) { return length(vertex.position - object_.node(node).initialPosition); };

    float best = std::numeric_limits<float>::max();
    for (int node : boundNodes_) {
        const float distance = distanceTo(node);
        if (distance < best) {
            best = distance;
            anchor.reference = node;
        }
    }
    if (anchor.reference == kNoNode)
        return false;

    const int wheelId = object_.node(anchor.reference).wheel;
    if (wheelId != kNoWheel && wheelId >= 0 && wheelId < object_.wheelCount()) {
        const Wheel& wheel = const_cast<BeamObject&>(object_).wheel(wheelId);
        anchor.reference = distanceTo(wheel.node2) <= distanceTo(wheel.node1) ? wheel.node2 : wheel.node1;
    }

    best = std::numeric_limits<float>::max();
    for (int node : boundNodes_) {
        if (node == anchor.reference)
            continue;
        const float distance = distanceTo(node);
        if (distance < best) {
            best = distance;
            anchor.nodeX = node;
        }
    }
    if (anchor.nodeX == kNoNode)
        return false;

    const Vector3 origin = object_.node(anchor.reference).initialPosition;
    const Vector3 axisX = unitVector(object_.node(anchor.nodeX).initialPosition - origin);
    best = std::numeric_limits<float>::max();
    for (int node : boundNodes_) {
        if (node == anchor.reference || node == anchor.nodeX)
            continue;
        const float cosine = dot(unitVector(object_.node(node).initialPosition - origin), axisX);
        const float distance = distanceTo(node);
        if (cosine >= -kMaxAxisCosine && cosine <= kMaxAxisCosine && distance < best) {
            best = distance;
            anchor.nodeY = node;
        }
    }
    if (anchor.nodeY == kNoNode)
        return false;

    const Vector3 axisY = unitVector(object_.node(anchor.nodeY).initialPosition - origin);
    const Vector3 planeNormal = unitVector(cross(axisX, axisY));
    best = std::numeric_limits<float>::max();
    for (int node : boundNodes_) {
        if (node == anchor.reference || node == anchor.nodeX || node == anchor.nodeY)
            continue;
        const float cosine = dot(unitVector(object_.node(node).initialPosition - origin), planeNormal);
        const float distance = distanceTo(node);
        if ((cosine <= -kMinPlaneCosine || cosine >= kMinPlaneCosine) && distance < best) {
            best = distance;
            anchor.nodeZ = node;
        }
    }

    if (anchor.nodeX > anchor.nodeY)
        std::swap(anchor.nodeX, anchor.nodeY);
    if (anchor.nodeZ != kNoNode) {
        if (anchor.nodeY > anchor.nodeZ)
            std::swap(anchor.nodeY, anchor.nodeZ);
        if (anchor.nodeX > anchor.nodeY)
            std::swap(anchor.nodeX, anchor.nodeY);
    }
    return true;
}

void FlexMesh::initialize()
{
    ready_ = false;
    if (!source_) {
        log::error("error creating vertex buffer for mesh " + name_);
        return;
    }
    anchors_.assign(restVertices_.size(), {});
    for (std::size_t i = 0; i < restVertices_.size(); ++i) {
        const Vertex& vertex = restVertices_[i];
        Anchor& anchor = anchors_[i];
        if (!anchorVertex(vertex, anchor)) {
            log::error("flexbody mesh " + name_ + " has too few suitable nodes");
            return;
        }
        const Vector3 origin = object_.node(anchor.reference).initialPosition;
        Matrix3 frame;
        frame.columnX = object_.node(anchor.nodeX).initialPosition - origin;
        frame.columnY = object_.node(anchor.nodeY).initialPosition - origin;
        frame.columnZ = anchor.nodeZ == kNoNode ? unitVector(cross(frame.columnX, frame.columnY))
                                                : object_.node(anchor.nodeZ).initialPosition - origin;
        const Matrix3 toFrame = inverse(frame);
        anchor.position = toFrame * (vertex.position - origin);
        anchor.normal = toFrame * unitVector(vertex.normal);
        anchor.tangent = toFrame * unitVector(vertex.tangent);
    }
    ready_ = true;
}

Matrix3 FlexMesh::frameOf(const Anchor& anchor) const
{
    const Vector3 origin = object_.node(anchor.reference).position;
    Matrix3 frame;
    frame.columnX = object_.node(anchor.nodeX).position - origin;
    frame.columnY = object_.node(anchor.nodeY).position - origin;
    frame.columnZ = anchor.nodeZ == kNoNode ? unitVector(cross(frame.columnX, frame.columnY))
                                            : object_.node(anchor.nodeZ).position - origin;
    return frame;
}

void FlexMesh::deform(std::vector<Vertex>& vertices) const
{
    vertices.resize(restVertices_.size());
    const Anchor* previous = nullptr;
    Matrix3 frame;
    Vector3 origin;
    for (std::size_t i = 0; i < anchors_.size(); ++i) {
        const Anchor& anchor = anchors_[i];
        if (!previous || anchor.reference != previous->reference || anchor.nodeX != previous->nodeX
            || anchor.nodeY != previous->nodeY || anchor.nodeZ != previous->nodeZ) {
            frame = frameOf(anchor);
            origin = object_.node(anchor.reference).position;
        }
        previous = &anchor;
        Vertex& vertex = vertices[i];
        vertex = restVertices_[i];
        vertex.position = frame * anchor.position + origin;
        vertex.normal = unitVector(frame * anchor.normal);
        vertex.tangent = unitVector(frame * anchor.tangent);
    }
}

void FlexMesh::breakAroundBeam(int beamId)
{
    if (!ready_ || !object_.hasBeam(beamId))
        return;
    const int node1 = object_.beam(beamId).node1;
    const int node2 = object_.beam(beamId).node2;
    for (std::size_t i = 0; i + 2 < indices_.size(); i += 3) {
        bool holds1 = false;
        bool holds2 = false;
        int matches = 0;
        for (std::size_t corner = 0; corner < 3; ++corner) {
            const Anchor& anchor = anchors_[indices_[i + corner]];
            holds1 = holds1 || anchor.holds(node1);
            holds2 = holds2 || anchor.holds(node2);
            matches += anchor.count(node1) + anchor.count(node2);
        }
        if (matches > 4 || (holds1 && holds2)) {
            indices_[i + 1] = indices_[i];
            indices_[i + 2] = indices_[i];
            indicesChanged_ = true;
        }
    }
}

void FlexMesh::restore()
{
    if (source_ && indices_ != source_->indices) {
        indices_ = source_->indices;
        indicesChanged_ = true;
    }
}

}
