#include "physics/beam_object.h"

#include "physics/fast_math.h"

#include <cmath>

namespace beamng {

BeamObject::BeamObject(const SimulationSettings& settings)
    : settings_(settings)
{
    nodes_.reserve(kMaxNodes);
    beams_.reserve(kMaxBeams);
}

void BeamObject::setListener(BeamObjectListener* listener)
{
    listener_ = listener;
}

void BeamObject::setOrigin(const Vector3& origin)
{
    origin_ = origin;
    spawnOrigin_ = origin;
}

void BeamObject::setSpawnRotation(const Quaternion& rotation)
{
    spawnRotation_ = rotation;
}

void BeamObject::setReferenceNode(int id)
{
    if (hasNode(id))
        referenceNode_ = id;
}

void BeamObject::setReferenceNodes(const ReferenceNodes& nodes)
{
    referenceNodes_ = nodes;
    setReferenceNode(nodes.reference);
}

void BeamObject::clear()
{
    nodes_.clear();
    beams_.clear();
    triangles_.clear();
    pressureGroups_.clear();
    rails_.clear();
    initialRails_.clear();
    slidenodes_.clear();
    initialSlidenodes_.clear();
    wheels_.clear();
    outsideHits_.clear();
    selfReactions_.clear();
    outsideReactions_.clear();
    referenceNodes_ = {};
    referenceNode_ = 0;
    bounds_ = {};
}

void BeamObject::setSkidMarkThreshold(float slipVelocity)
{
    skidMarkThreshold_ = slipVelocity;
}

int BeamObject::addNode(const NodeDescription& description)
{
    if (nodeCount() >= kMaxNodes)
        return kNoNode;
    const int id = nodeCount();
    nodes_.emplace_back();
    setNode(id, description);
    return id;
}

bool BeamObject::setNode(int id, const NodeDescription& description)
{
    if (!hasNode(id))
        return false;

    Node node;
    node.position = description.position * settings_.spawnScale;
    node.worldPosition = origin_ + node.position;
    node.initialPosition = node.position;
    node.type = description.type;
    node.frictionCoefficient = description.frictionCoefficient;
    node.collisionGroup = description.firstGroup == kNoCollisionGroup ? id : -1 - description.firstGroup;
    node.selfCollides = description.selfCollision;
    node.collides = description.collision;
    nodes_[id] = node;

    setNodeMass(id, settings_.spawnScale * description.mass);
    return true;
}

void BeamObject::setNodeMass(int id, float mass)
{
    if (!hasNode(id))
        return;
    Node& node = nodes_[id];
    node.mass = mass;
    node.massOverTimeStep = mass / settings_.timeStep;
    node.timeStepOverMass = settings_.timeStep / mass;
    node.weight = settings_.gravity * mass;
}

void BeamObject::setNodeMaterial(int id, int material)
{
    if (hasNode(id))
        nodes_[id].material = material;
}

void BeamObject::setNodePair(int id, int pairedNode)
{
    if (hasNode(id) && pairedNode >= 0 && pairedNode < kMaxNodes)
        nodes_[id].pairedNode = pairedNode;
}

float BeamObject::dampLimit(const Beam& beam) const
{
    return minimum(nodes_[beam.node1].mass, nodes_[beam.node2].mass) / settings_.timeStep;
}

int BeamObject::addBeam(const BeamDescription& description)
{
    if (beamCount() >= kMaxBeams || !hasNode(description.node1) || !hasNode(description.node2))
        return -1;
    const int id = beamCount();
    beams_.emplace_back();
    setBeam(id, description);
    return id;
}

bool BeamObject::setBeam(int id, const BeamDescription& description)
{
    if (!hasBeam(id) || !hasNode(description.node1) || !hasNode(description.node2))
        return false;

    Beam beam;
    beam.node1 = description.node1;
    beam.node2 = description.node2;

    const Node& node1 = nodes_[beam.node1];
    const Node& node2 = nodes_[beam.node2];
    const float maxDamp = (1.0f / settings_.timeStep) * minimum(node1.mass, node2.mass);

    beam.spring = description.spring;
    beam.damp = minimum(description.damp, maxDamp);
    beam.restLength = length(node1.position - node2.position) * description.precompression;
    beam.referenceLength = beam.restLength;
    beam.lastTriggerLength = beam.restLength;
    beam.strength = description.strength;
    beam.compressionDeformForce = description.deform;
    beam.expansionDeformForce = -description.deform;
    beam.yieldForce = minimum(description.strength, std::fabs(description.deform));

    beam.initialRestLength = beam.restLength;
    beam.initialDamp = description.damp;
    beam.initialStrength = beam.strength;
    beam.initialYieldForce = beam.yieldForce;
    beam.initialCompressionDeformForce = beam.compressionDeformForce;
    beam.initialExpansionDeformForce = beam.expansionDeformForce;

    beams_[id] = beam;
    return true;
}

void BeamObject::makeAnisotropic(int id, float expansionSpring, float expansionDamp, float longBound)
{
    if (!hasBeam(id))
        return;
    Beam& beam = beams_[id];
    const float maxDamp = (1.0f / settings_.timeStep) * minimum(nodes_[beam.node1].mass, nodes_[beam.node2].mass);

    beam.type = BeamType::Anisotropic;
    beam.initialType = beam.type;
    beam.anisotropic.expansionSpring = expansionSpring;
    beam.anisotropic.expansionDamp = minimum(expansionDamp, maxDamp);
    beam.anisotropic.longBoundLength = beam.referenceLength * longBound;
}

void BeamObject::makeBounded(int id, const BoundedBeamDescription& description)
{
    if (!hasBeam(id))
        return;
    Beam& beam = beams_[id];
    const float maxDamp = dampLimit(beam);

    beam.type = BeamType::Bounded;
    beam.initialType = beam.type;

    BoundedBeam& bounded = beam.bounded;
    bounded.longBound = description.longBound;
    bounded.shortBound = description.shortBound;
    bounded.limitSpring = description.limitSpring;
    bounded.limitDamp = minimum(description.limitDamp, maxDamp);
    bounded.compressionDamp = minimum(beam.damp, maxDamp);
    bounded.reboundDamp = minimum(description.reboundDamp, maxDamp);
    bounded.fastCompressionDamp = minimum(description.fastDamp, maxDamp);
    bounded.fastReboundDamp = minimum(description.fastReboundDamp, maxDamp);
    bounded.dampVelocitySplit = description.dampVelocitySplit;
}

void BeamObject::makePressured(int id, float pressure, float surface, float volumeCoefficient, float maxPressure)
{
    if (!hasBeam(id))
        return;
    Beam& beam = beams_[id];

    beam.type = BeamType::Pressured;
    beam.initialType = beam.type;
    beam.compressionDeformForce = kUnlimited;
    beam.initialCompressionDeformForce = kUnlimited;

    PressuredBeam& pressured = beam.pressured;
    pressured.surface = surface;
    pressured.volumeCoefficient = volumeCoefficient;
    pressured.initialPressure = pressure;
    pressured.pressureWork = pressure * beam.referenceLength * surface;
    pressured.initialPressureWork = pressured.pressureWork;
    pressured.fixedVolumeLength = (1.0f - volumeCoefficient) * beam.referenceLength;
    pressured.atmosphericForce = surface * kAtmosphericPressure;
    pressured.maxForce = maximum(surface * maxPressure - pressured.atmosphericForce, 0.0f);
    pressured.initialMaxForce = pressured.maxForce;

    beam.yieldForce = minimum(pressured.maxForce, minimum(beam.strength, beam.expansionDeformForce));
    beam.initialYieldForce = beam.yieldForce;
}

void BeamObject::setDeformationTriggerRatio(int id, float ratio)
{
    if (!hasBeam(id))
        return;
    beams_[id].deformationTriggerRatio = ratio;
    beams_[id].initialDeformationTriggerRatio = ratio;
}

void BeamObject::setBeamSpringDamp(int id, float spring, float damp, float expansionSpring, float expansionDamp)
{
    if (!hasBeam(id))
        return;
    Beam& beam = beams_[id];
    const float maxDamp = dampLimit(beam);

    if (spring >= 0.0f)
        beam.spring = spring;
    if (damp >= 0.0f && beam.type != BeamType::Bounded) {
        beam.initialDamp = damp;
        beam.damp = minimum(damp, maxDamp);
    }
    if (beam.type != BeamType::Anisotropic)
        return;
    if (expansionSpring >= 0.0f)
        beam.anisotropic.expansionSpring = expansionSpring;
    if (expansionDamp >= 0.0f) {
        beam.initialExpansionDamp = expansionDamp;
        beam.anisotropic.expansionDamp = minimum(expansionDamp, maxDamp);
    }
}

void BeamObject::setBeamPressure(int id, float relativePressure, float maxPressure, float spring, float damp)
{
    if (!hasBeam(id) || beams_[id].type != BeamType::Pressured)
        return;
    Beam& beam = beams_[id];
    PressuredBeam& pressured = beam.pressured;

    if (spring >= 0.0f)
        beam.spring = spring;
    if (beam.damp >= 0.0f) {
        const float maxDamp = (1.0f / settings_.timeStep) * minimum(nodes_[beam.node1].mass, nodes_[beam.node2].mass);
        beam.initialDamp = damp;
        beam.damp = minimum(damp, maxDamp);
    }

    const float pressure = relativePressure < 0.0f ? pressured.initialPressure
                                                   : relativePressure + kAtmosphericPressure;
    pressured.pressureWork = beam.referenceLength * pressure * pressured.surface;

    if (maxPressure >= 0.0f) {
        pressured.maxForce = maximum(pressured.surface * maxPressure - pressured.atmosphericForce, 0.0f);
        beam.yieldForce = minimum(pressured.maxForce, minimum(beam.strength, beam.expansionDeformForce));
    }
}

void BeamObject::reset()
{
    wind_ = {};
    waterFlow_ = {};
    resetNodesAndBeams();
    resetWheels();
    resetTriangles();
    rails_ = initialRails_;
    slidenodes_ = initialSlidenodes_;
}

void BeamObject::moveOriginToReference()
{
    if (hasNode(referenceNode_))
        origin_ = nodes_[referenceNode_].worldPosition;
}

void BeamObject::placeReferenceAt(const Vector3& position)
{
    setOrigin(hasNode(referenceNode_) ? position - nodes_[referenceNode_].initialPosition : position);
}

void BeamObject::recenterNodes()
{
    if (!hasNode(referenceNode_))
        return;
    const Vector3 center = nodes_[referenceNode_].position;
    bounds_ = {};
    for (Node& node : nodes_) {
        node.position -= center;
        bounds_.include({node.position, node.position});
    }
}

void BeamObject::resetNodesAndBeams()
{
    origin_ = spawnOrigin_;

    for (Node& node : nodes_) {
        node.position = node.initialPosition;
        node.worldPosition = origin_ + node.position;
        node.velocity = {};
        node.force = {};
        node.timeStepOverMass = settings_.timeStep / node.mass;
        node.weight = node.mass * settings_.gravity;
        node.mediumSurfaceHeight = 0.0f;
    }
    rotateAroundReferenceNode(spawnRotation_);

    for (Beam& beam : beams_) {
        beam.type = beam.initialType;
        beam.restLength = beam.initialRestLength;
        beam.yieldForce = beam.initialYieldForce;
        beam.strength = beam.initialStrength;
        beam.compressionDeformForce = beam.initialCompressionDeformForce;
        beam.expansionDeformForce = beam.initialExpansionDeformForce;
        beam.deformationTriggerRatio = beam.initialDeformationTriggerRatio;
        beam.lastTriggerLength = beam.referenceLength;
        if (beam.type == BeamType::Pressured) {
            beam.pressured.maxForce = beam.pressured.initialMaxForce;
            beam.pressured.pressureWork = beam.pressured.initialPressureWork;
        }
    }
}

void BeamObject::rotateAroundReferenceNode(const Quaternion& rotation)
{
    if (!hasNode(referenceNode_))
        return;
    const Vector3 pivot = nodes_[referenceNode_].position;
    for (Node& node : nodes_) {
        node.position = rotateByInverse(rotation, node.position - pivot) + pivot;
        node.worldPosition = origin_ + node.position;
    }
}

}
