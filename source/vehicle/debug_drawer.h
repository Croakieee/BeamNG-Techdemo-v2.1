#pragma once

#include "physics/beam_object.h"
#include "vehicle/prop.h"

#include <string>
#include <vector>

namespace beamng {

struct DebugLine {
    Vector3 from;
    Vector3 to;
    Color color;
};

struct DebugSphere {
    Vector3 center;
    float radius = 0.1f;
    Color color;
};

struct DebugText {
    Vector3 position;
    Color color;
    std::string text;
};

class DebugDrawer {
public:
    explicit DebugDrawer(const BeamObject& object) : object_(object) {}

    void drawLine(Vector3 from, Vector3 to, Color color);
    void drawNodeLine(int node1, int node2, Color color);
    void drawBeam(int beam) { drawBeamAlpha(beam, 255); }
    void drawBeamAlpha(int beam, int alpha);
    void drawBeamColor(int beam, Color color);
    void drawBeam3d(int beam, float radius, Color color);
    void drawBeams(int mode);
    void drawColTris(int mode, Color inner, Color outer);
    void drawSphere(float radius, Vector3 position, Color color);
    void drawNodeSphere(int node, float radius, Color color);
    void drawText(Vector3 position, Color color, const std::string& text);
    void drawNodeText(int node, Color color, const std::string& text, float maxDistance);
    void drawNodeTextWithOffset(int node, Color color, const std::string& text, float maxDistance, Vector3 offset);
    void drawNodeNumbers(Color color, float maxDistance);
    void showDebug(bool enabled) { enabled_ = enabled; }

    bool enabled() const { return enabled_; }
    void clear();
    const std::vector<DebugLine>& lines() const { return lines_; }
    const std::vector<DebugSphere>& spheres() const { return spheres_; }
    const std::vector<DebugText>& texts() const { return texts_; }

    Vector3 lastFocusPos;
    bool drawTerrainDebug = false;
    bool drawCollisionTris = false;

private:
    bool isNear(int node, float maxDistance) const;

    const BeamObject& object_;
    bool enabled_ = false;
    std::vector<DebugLine> lines_;
    std::vector<DebugSphere> spheres_;
    std::vector<DebugText> texts_;
};

}
