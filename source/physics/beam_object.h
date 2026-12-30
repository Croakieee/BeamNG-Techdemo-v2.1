#pragma once

#include "physics/beam.h"
#include "physics/ground_model.h"
#include "physics/node.h"
#include "physics/node_broadphase.h"
#include "physics/quaternion.h"
#include "physics/rail.h"
#include "physics/settings.h"
#include "physics/static_collision.h"
#include "physics/terrain.h"
#include "physics/triangle.h"
#include "physics/wheel.h"

#include <vector>

namespace beamng {

struct GroundContact {
    int node = kNoNode;
    int nodeMaterial = 0;
    int groundCollisionType = 0;
    Vector3 position;
    Vector3 normal;
    Vector3 velocity;
    float perpendicularVelocity = 0.0f;
    float slipVelocity = 0.0f;
    float slipForce = 0.0f;
    float depth = 0.0f;
    float normalForce = 0.0f;
};

struct SkidMark {
    Vector3 position;
    Vector3 normal;
    float opacity = 1.0f;
};

class BeamObjectListener {
public:
    virtual ~BeamObjectListener() = default;
    virtual void onBeamBroken(int, float) {}
    virtual void onBeamDeformed(int, float) {}
    virtual void onGroundContact(const GroundContact&) {}
    virtual void onSkidMark(const SkidMark&) {}
    virtual void onFrame(float) {}
    virtual void onPhysicsStep(float) {}
};

struct BeamStatistics {
    int beamCount = 0;
    int nodeCount = 0;
    int brokenBeams = 0;
    int deformedBeams = 0;
    int wheelCount = 0;
    float totalWeight = 0.0f;
    float wheelWeight = 0.0f;
};

struct ReferenceNodes {
    int reference = kNoNode;
    int back = kNoNode;
    int left = kNoNode;
    int up = kNoNode;
    int leftCorner = kNoNode;
    int rightCorner = kNoNode;
};

class BeamObject {
public:
    explicit BeamObject(const SimulationSettings& settings);

    void setListener(BeamObjectListener* listener);
    void setOrigin(const Vector3& origin);
    const Vector3& origin() const { return origin_; }
    void setSpawnRotation(const Quaternion& rotation);
    void setReferenceNode(int id);
    void setReferenceNodes(const ReferenceNodes& nodes);
    void clear();
    void setLoaded(bool loaded) { loaded_ = loaded; }
    bool loaded() const { return loaded_; }
    void setSkidMarkThreshold(float slipVelocity);

    int addNode(const NodeDescription& description);
    bool setNode(int id, const NodeDescription& description);
    void setNodeMass(int id, float mass);
    void setNodeMaterial(int id, int material);
    void setNodePair(int id, int pairedNode);

    int addBeam(const BeamDescription& description);
    bool setBeam(int id, const BeamDescription& description);
    void makeAnisotropic(int id, float expansionSpring, float expansionDamp, float longBound);
    void makeBounded(int id, const BoundedBeamDescription& description);
    void makePressured(int id, float pressure, float surface, float volumeCoefficient, float maxPressure);
    void setDeformationTriggerRatio(int id, float ratio);
    void setBeamSpringDamp(int id, float spring, float damp, float expansionSpring, float expansionDamp);
    void setBeamPressure(int id, float relativePressure, float maxPressure, float spring, float damp);
    void breakBeam(int id);

    int addTriangle(const TriangleDescription& description);
    void breakTriangle(int id);
    void setGroupPressure(int id, float pressure);
    void deflatePressureGroup(int id);

    int addRail(bool looped);
    int addRailLink(int railId, int nodeId, bool capped, bool broken);
    void breakRails(int beamId);
    int addSlidenode(const SlidenodeDescription& description);
    bool attachSlidenode(int id, int railId);
    void detachSlidenode(int id);

    int addWheel(int node1, int node2, int armNode);
    void addWheelNode(int wheelId, int nodeId);

    void setGravity(float gravity);
    void applyForce(int nodeId, int towardsNodeId, float force);
    float applyTorque(int node1, int node2, int node3, float torque);
    void setBeamLength(int id, float length);
    void setBeamLengthReferenceRatio(int id, float ratio);

    float beamForce(int id) const;
    float nodeForceAlongBeam(int nodeId, int beamId) const;
    float nodeForceTowards(int nodeId, int towardsNodeId) const;
    float nodeVelocityTowards(int nodeId, int towardsNodeId) const;
    bool inWater(int nodeId) const;
    bool beamIsBroken(int id) const;
    float beamRestLength(int id) const;
    float beamReferenceLength(int id) const;
    float beamLength(int id) const;
    float beamLengthRestRatio(int id) const;
    float beamLengthReferenceRatio(int id) const;
    float beamCurrentLengthReferenceRatio(int id) const;
    float hydroDisplacement(int id) const;
    float hydroDisplacementFrom(int id, float ratio) const;
    float heading() const;
    Vector3 direction() const;
    Vector3 directionUp() const;
    Vector3 centerOfGravity(bool withoutWheels) const;
    Vector3 velocity() const;
    BeamStatistics statistics() const;

    void setWind(const Vector3& velocity) { wind_ = velocity; }
    void setWaterFlow(const Vector3& velocity) { waterFlow_ = velocity; }

    void reset();
    void rotateAroundReferenceNode(const Quaternion& rotation);

    void integrateNodes(float timeStep);
    void moveOriginToReference();
    void placeReferenceAt(const Vector3& position);
    void recenterNodes();
    void applyBeamForces();
    void applySlidenodeForces();
    void applyTriangleForces();
    void applyWheelForces(float timeStep);
    void applyGroundForces(const Terrain& terrain, const StaticCollision& staticCollision,
                           const std::vector<GroundModel>& groundModels, const SurfaceMaterial& staticSurface, bool report);
    void findTriangleContacts(int objectIndex, const std::vector<BeamObject*>& objects, const NodeBroadphase& broadphase,
                              const std::vector<GroundModel>& groundModels);
    void resolveOutsideContacts(const std::vector<BeamObject*>& objects, const std::vector<GroundModel>& groundModels, bool report);
    void applyGroundContact(int node, const Vector3& normal, const GroundModel& ground,
                            float layerDepth, float penetration, bool report);

    int nodeCount() const { return static_cast<int>(nodes_.size()); }
    int beamCount() const { return static_cast<int>(beams_.size()); }
    const Node& node(int id) const { return nodes_[id]; }
    Node& node(int id) { return nodes_[id]; }
    const Beam& beam(int id) const { return beams_[id]; }
    int triangleCount() const { return static_cast<int>(triangles_.size()); }
    const CollisionTriangle& triangle(int id) const { return triangles_[id]; }
    const PressureGroup& pressureGroup(int id) const { return pressureGroups_[id]; }
    const Slidenode& slidenode(int id) const { return slidenodes_[id]; }
    int wheelCount() const { return static_cast<int>(wheels_.size()); }
    Wheel& wheel(int id) { return wheels_[id]; }
    Vector3 referencePosition() const { return hasNode(referenceNode_) ? nodes_[referenceNode_].worldPosition : origin_; }
    const ReferenceNodes& referenceNodes() const { return referenceNodes_; }
    BeamObjectListener* listener() const { return listener_; }
    bool hasNode(int id) const { return id >= 0 && id < nodeCount(); }
    bool hasBeam(int id) const { return id >= 0 && id < beamCount(); }
    const Bounds& bounds() const { return bounds_; }

private:
    struct RailPoint {
        int rail = kNoRail;
        int link = kNoRailLink;
        float fraction = 0.0f;
        float distance = 0.0f;
        Vector3 offset;
    };

    bool hasRail(int id) const;
    bool hasPressureGroup(int id) const;
    float distanceBetweenBeamNodes(const Beam& beam) const;
    float dampLimit(const Beam& beam) const;

    void resetNodesAndBeams();
    void resetTriangles();
    void resetWheels();

    RailPoint nearestRailPoint(int nodeId, int railId) const;
    bool attachToNearestLink(Slidenode& slidenode, bool snapToRail);
    bool pullTowardsRailEnd(Slidenode& slidenode, int linkNode, float spring, float strength);

    void resolveTriangleHit(const TriangleHit& hit, BeamObject& other, const std::vector<GroundModel>& groundModels,
                            std::vector<TriangleReaction>& reactions, bool report);
    void applyReactions(const std::vector<TriangleReaction>& reactions);

    float deformBeam(int id, float force, float spring, float length, float extension);
    void reportDeformation(int id);

    void applySolidGround(int node, const Vector3& normal, const GroundModel& ground,
                          float perpendicularVelocity, float penetration, bool report);
    void applyFluidGround(int node, const Vector3& normal, const GroundModel& ground,
                          float perpendicularVelocity, float penetration, bool report);
    void leaveSkidMark(int node, const Vector3& normal);
    void reportContact(int node, const Vector3& normal, const GroundModel& ground,
                       float perpendicularVelocity, float slipVelocity, float slipForce,
                       float depth, float normalForce);

    SimulationSettings settings_;
    BeamObjectListener* listener_ = nullptr;
    Vector3 origin_;
    Vector3 spawnOrigin_;
    Quaternion spawnRotation_;
    int referenceNode_ = 0;
    ReferenceNodes referenceNodes_;
    bool loaded_ = true;
    float skidMarkThreshold_ = 2.0f;
    std::vector<Node> nodes_;
    std::vector<Beam> beams_;
    std::vector<CollisionTriangle> triangles_;
    std::vector<PressureGroup> pressureGroups_;
    std::vector<Rail> rails_;
    std::vector<Rail> initialRails_;
    std::vector<Slidenode> slidenodes_;
    std::vector<Slidenode> initialSlidenodes_;
    std::vector<Wheel> wheels_;
    Vector3 wind_;
    Vector3 waterFlow_;
    Bounds bounds_;

    std::vector<NodeReference> candidates_;
    std::vector<TriangleHit> outsideHits_;
    std::vector<TriangleReaction> selfReactions_;
    std::vector<TriangleReaction> outsideReactions_;
};

}
