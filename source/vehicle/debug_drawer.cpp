#include "vehicle/debug_drawer.h"

namespace beamng {

namespace {

constexpr int kSkeletonIntactBeams = 1;
constexpr int kSkeletonBrokenBeams = 3;

Color beamColor(BeamType type)
{
    switch (type) {
    case BeamType::Normal: return {0, 255, 0, 255};
    case BeamType::Anisotropic: return {255, 0, 255, 255};
    case BeamType::Bounded: return {37, 100, 0, 255};
    case BeamType::Pressured: return {96, 128, 200, 255};
    case BeamType::Broken: return {255, 0, 0, 255};
    }
    return {0, 255, 255, 255};
}

}

void DebugDrawer::clear()
{
    lines_.clear();
    spheres_.clear();
    texts_.clear();
}

void DebugDrawer::drawLine(Vector3 from, Vector3 to, Color color)
{
    lines_.push_back({from, to, color});
}

void DebugDrawer::drawNodeLine(int node1, int node2, Color color)
{
    if (object_.hasNode(node1) && object_.hasNode(node2))
        drawLine(object_.node(node1).worldPosition, object_.node(node2).worldPosition, color);
}

void DebugDrawer::drawBeamAlpha(int beam, int alpha)
{
    if (!object_.hasBeam(beam))
        return;
    Color color = beamColor(object_.beam(beam).type);
    color.a = object_.beam(beam).type == BeamType::Broken ? 255 : alpha;
    drawBeamColor(beam, color);
}

void DebugDrawer::drawBeamColor(int beam, Color color)
{
    if (object_.hasBeam(beam))
        drawNodeLine(object_.beam(beam).node1, object_.beam(beam).node2, color);
}

void DebugDrawer::drawBeam3d(int beam, float, Color color)
{
    drawBeamColor(beam, color);
}

void DebugDrawer::drawBeams(int mode)
{
    for (int beam = 0; beam < object_.beamCount(); ++beam) {
        const bool broken = object_.beam(beam).type == BeamType::Broken;
        if ((mode == kSkeletonIntactBeams && broken) || (mode == kSkeletonBrokenBeams && !broken))
            continue;
        drawBeamAlpha(beam, 255);
    }
}

void DebugDrawer::drawColTris(int mode, Color inner, Color)
{
    if (mode != 0)
        return;
    for (int id = 0; id < object_.triangleCount(); ++id) {
        const CollisionTriangle& triangle = object_.triangle(id);
        if (triangle.state != TriangleState::Active)
            continue;
        inner.a = 255;
        drawNodeLine(triangle.node1, triangle.node2, inner);
        drawNodeLine(triangle.node2, triangle.node3, inner);
        drawNodeLine(triangle.node3, triangle.node1, inner);
    }
}

void DebugDrawer::drawSphere(float radius, Vector3 position, Color color)
{
    spheres_.push_back({position, radius, color});
}

void DebugDrawer::drawNodeSphere(int node, float radius, Color color)
{
    if (object_.hasNode(node))
        drawSphere(radius, object_.node(node).worldPosition, color);
}

void DebugDrawer::drawText(Vector3 position, Color color, const std::string& text)
{
    texts_.push_back({position, color, text});
}

bool DebugDrawer::isNear(int node, float maxDistance) const
{
    return object_.hasNode(node)
        && (maxDistance <= 0.0f || length(object_.node(node).worldPosition - lastFocusPos) <= maxDistance);
}

void DebugDrawer::drawNodeText(int node, Color color, const std::string& text, float maxDistance)
{
    if (isNear(node, maxDistance))
        drawText(object_.node(node).worldPosition, color, text);
}

void DebugDrawer::drawNodeTextWithOffset(int node, Color color, const std::string& text, float maxDistance, Vector3 offset)
{
    if (isNear(node, maxDistance))
        drawText(object_.node(node).worldPosition + offset, color, text);
}

void DebugDrawer::drawNodeNumbers(Color color, float maxDistance)
{
    for (int node = 0; node < object_.nodeCount(); ++node)
        drawNodeText(node, color, std::to_string(node), maxDistance);
}

}
