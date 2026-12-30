#include "vehicle/vehicle.h"

#include "engine/beam_engine.h"
#include "platform/file_system.h"
#include "platform/log.h"
#include "scripting/bindings.h"

#include <algorithm>
#include <utility>

namespace beamng {

namespace {

constexpr const char* kDefaultScript = "lua/vehicle/default.lua";

}

Vehicle::Vehicle(BeamEngine& engine, BeamObject& body, int slot, int number, std::string directory)
    : engine_(engine), body_(body), slot_(slot), number_(number), directory_(std::move(directory)), camera_(body), debugDrawer_(body)
{
    if (!directory_.empty() && directory_.back() != '/')
        directory_ += '/';
    if (const auto library = engine_.host().vehicleMeshes(directory_))
        meshes_ = std::make_shared<MeshContainer>(library);
    body_.setListener(this);
    body_.setLoaded(false);
}

Vehicle::~Vehicle()
{
    if (vehicleDestroy_)
        vehicleDestroy_();
    body_.setListener(nullptr);
}

bool Vehicle::load()
{
    lua_ = std::make_unique<script::LuaState>("V" + std::to_string(slot_));
    script::registerVehicle(*lua_, *this);

    const std::string ownScript = directory_ + "init.lua";
    if (!lua_->runFile(files::fileExists(ownScript) ? ownScript : kDefaultScript))
        return false;
    graphicsStep_.bind(*lua_, "graphicsStep");
    graphicsStepLocal_.bind(*lua_, "graphicsStepLocal");
    physicsStep_.bind(*lua_, "physicsStep");
    beamBroken_.bind(*lua_, "beamBroken");
    beamDeformed_.bind(*lua_, "beamDeformed");
    vehicleResetted_.bind(*lua_, "vehicleResetted");
    vehicleDestroy_.bind(*lua_, "vehicleDestroy");
    particleEmitted_.bind(*lua_, "particleEmitted");
    activated_.bind(*lua_, "activated");
    debugDraw_.bind(*lua_, "debugDraw");

    script::LuaFunction initialize;
    initialize.bind(*lua_, "init");
    return initialize(directory_) && body_.loaded();
}

void Vehicle::place(const Vector3& position, const Quaternion& rotation)
{
    body_.placeReferenceAt(position);
    body_.setSpawnRotation(rotation);
    requestReset(kResetPhysics);
}

void Vehicle::queueLuaCommand(const std::string& command)
{
    commands_.push_back(command);
}

void Vehicle::runCommands()
{
    const std::vector<std::string> commands = std::exchange(commands_, {});
    for (const std::string& command : commands)
        lua_->runString(command);
}

void Vehicle::clear()
{
    body_.clear();
    body_.setLoaded(false);
    flexMeshes_.clear();
    props_.clear();
    camera_.clear();
    contacts_.clear();
    vehicleDestroy_();
}

void Vehicle::reset()
{
    body_.reset();
    body_.moveOriginToReference();
    body_.recenterNodes();
    for (const auto& mesh : flexMeshes_)
        mesh->restore();
    contacts_.clear();
    camera_.resetView();
    vehicleResetted_(false);
}

void Vehicle::processRequests()
{
    const int flags = std::exchange(resetFlags_, 0);
    if ((flags & kResetCompletely) != 0)
        clear();
    if ((flags & kResetPhysics) != 0)
        reset();

    runCommands();

    if (activationMode != reportedActivation_) {
        reportedActivation_ = activationMode;
        activated_(activationMode);
    }
    debugDrawer_.clear();
    if (debugDrawer_.enabled() && body_.loaded())
        debugDraw_();
}

void Vehicle::onFrame(float simulatedTime)
{
    processRequests();
    body_.setSkidMarkThreshold(slipTireMarkThreshold);
    if (!body_.loaded())
        return;
    if (!engine_.world().paused()) {
        graphicsStep_(simulatedTime);
        graphicsStepLocal_(simulatedTime);
    }
    reportContacts();
    moveSounds();
}

void Vehicle::onPhysicsStep(float timeStep)
{
    physicsStep_(timeStep);
}

void Vehicle::onBeamBroken(int beam, float energy)
{
    beamBroken_(beam, energy);
}

void Vehicle::onBeamDeformed(int beam, float ratio)
{
    beamDeformed_(beam, ratio);
}

void Vehicle::onGroundContact(const GroundContact& contact)
{
    contacts_.push_back(contact);
}

void Vehicle::onSkidMark(const SkidMark& mark)
{
    skidMarks_.push_back(mark);
}

void Vehicle::reportContacts()
{
    const std::vector<GroundContact> contacts = std::exchange(contacts_, {});
    for (const GroundContact& contact : contacts) {
        ParticleData particle;
        particle.node = contact.node;
        particle.position = contact.position;
        particle.normal = contact.normal;
        particle.nodeVelocity = contact.velocity;
        particle.perpendicularVelocity = contact.perpendicularVelocity;
        particle.slipVelocity = contact.slipVelocity;
        particle.slipForce = contact.slipForce;
        particle.normalForce = contact.normalForce;
        particle.depth = contact.depth;
        particle.materialId1 = std::max(contact.nodeMaterial, contact.groundCollisionType);
        particle.materialId2 = std::min(contact.nodeMaterial, contact.groundCollisionType);
        particleEmitted_(particle);
    }
}

void Vehicle::moveSounds()
{
    for (const AttachedSound& sound : sounds_) {
        if (!body_.hasNode(sound.node))
            continue;
        sound.source->setPosition(body_.node(sound.node).worldPosition);
        sound.source->setVelocity(body_.node(sound.node).velocity);
    }
}

void Vehicle::updateVisuals()
{
    for (const auto& prop : props_)
        prop->update();
}

int Vehicle::setFlexMesh(const std::string& name)
{
    flexMeshes_.push_back(std::make_unique<FlexMesh>(body_, name, meshes_ ? meshes_->findMesh(name) : nullptr));
    return flexMeshCount() - 1;
}

int Vehicle::setProp(const std::string& name)
{
    props_.push_back(std::make_unique<Prop>(body_, propCount(), name, meshes_ ? meshes_->findMesh(name) : nullptr));
    return propCount() - 1;
}

void Vehicle::breakMeshes(int beam)
{
    for (const auto& mesh : flexMeshes_)
        mesh->breakAroundBeam(beam);
}

void Vehicle::finishLoading()
{
    body_.setLoaded(true);
}

void Vehicle::addParticle(const ParticleData& particle)
{
    particles_.push_back({particle.particleType, particle.position, particle.normal, particle.nodeVelocity, particle.width, particle.count});
}

void Vehicle::addParticleByNodes(int from, int towards, float speed, int type, float width, int count, bool relative)
{
    if (!body_.hasNode(from) || !body_.hasNode(towards) || count == 0)
        return;
    const Node& start = body_.node(from);
    Vector3 velocity = normalized(body_.node(towards).position - start.position) * speed;
    if (relative)
        velocity += start.velocity;
    particles_.push_back({type, start.worldPosition, {}, velocity, width, count});
}

void Vehicle::attachSound(SoundSource* source, int node)
{
    if (source && body_.hasNode(node))
        sounds_.push_back({source, node});
}

void Vehicle::playSoundOnce(const std::string& profile, float volume, float pitch, int node)
{
    if (body_.hasNode(node))
        engine_.host().playSoundOnce(profile, body_.node(node).worldPosition, volume, pitch);
}

void Vehicle::executeJavaScript(const std::string& code, int level)
{
    engine_.host().executeJavaScript(code, level);
}

std::vector<ParticleBurst> Vehicle::takeParticles()
{
    return std::exchange(particles_, {});
}

std::vector<SkidMark> Vehicle::takeSkidMarks()
{
    return std::exchange(skidMarks_, {});
}

}
