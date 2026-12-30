#include "engine/beam_engine.h"
#include "scripting/bindings.h"

namespace beamng::script {

namespace {

int newGroundModel(lua_State* L)
{
    pushCopy(L, GroundModel{});
    return 1;
}

int setGroundModelFromLua(lua_State* L)
{
    checkObject<BeamEngine>(L, 1).setGroundModel(checkObject<GroundModel>(L, 2), luaL_checkstring(L, 3));
    return 0;
}

int spawnObject(lua_State* L)
{
    BeamEngine& engine = checkObject<BeamEngine>(L, 1);
    const std::string directory = luaL_checkstring(L, 2);
    const Vector3* position = toObject<Vector3>(L, 3);
    const Quaternion* rotation = toObject<Quaternion>(L, 4);
    pushPointer(L, engine.spawnObject(directory, position ? *position : Vector3{}, rotation ? *rotation : Quaternion{}));
    return 1;
}

int executeJavaScript(lua_State* L)
{
    checkObject<GameHost>(L, 1).executeJavaScript(luaL_checkstring(L, 2), luaL_optint(L, 3, 0));
    return 0;
}

int ignore(lua_State*)
{
    return 0;
}

int createSoundSource(lua_State* L)
{
    pushPointer(L, checkObject<GameHost>(L, 1).createSoundSource(luaL_checkstring(L, 2)));
    return 1;
}

int deleteSoundSource(lua_State* L)
{
    if (SoundSource* source = toObject<SoundSource>(L, 2))
        checkObject<GameHost>(L, 1).deleteSoundSource(source);
    return 0;
}

int terrainHeight(lua_State* L)
{
    lua_pushnumber(L, static_cast<lua_Number>(checkObject<Terrain>(L, 1).heightAt(checkObject<Vector3>(L, 2))));
    return 1;
}

int terrainNormal(lua_State* L)
{
    pushCopy(L, checkObject<Terrain>(L, 1).normalAt(checkObject<Vector3>(L, 2)));
    return 1;
}

void registerEngineClasses(lua_State* L, BeamEngine& engine)
{
    ClassBuilder<GroundModel>(L, "groundModel")
        .constructor(newGroundModel)
        .field<&GroundModel::adhesionVelocity>("adhesionVelocity")
        .field<&GroundModel::defaultDepth>("defaultDepth")
        .field<&GroundModel::staticFrictionCoefficient>("staticFrictionCoefficient")
        .field<&GroundModel::slidingFrictionCoefficient>("slidingFrictionCoefficient")
        .field<&GroundModel::hydrodynamicFriction>("hydrodynamicFriction")
        .field<&GroundModel::stribeckVelocity>("stribeckVelocity")
        .field<&GroundModel::strength>("strength")
        .field<&GroundModel::collisionType>("collisiontype")
        .field<&GroundModel::fluidDensity>("fluidDensity")
        .field<&GroundModel::flowConsistencyIndex>("flowConsistencyIndex")
        .field<&GroundModel::flowBehaviorIndex>("flowBehaviorIndex")
        .field<&GroundModel::dragAnisotropy>("dragAnisotropy")
        .field<&GroundModel::skidMarks>("skidMarks");

    ClassBuilder<BeamEngine>(L, "BeamEngineClass")
        .method<&BeamEngine::resetGroundModels>("resetGroundModels")
        .method("setGroundModel", setGroundModelFromLua)
        .method<&BeamEngine::deleteAllObjects>("deleteAllObjects")
        .method<&BeamEngine::update>("update")
        .method<&BeamEngine::enabled>("getEnabled")
        .method<&BeamEngine::setEnabled>("setEnabled")
        .method<&BeamEngine::setSimulationTimeScale>("setSimulationTimeScale")
        .method<&BeamEngine::simulationTimeScale>("getSimulationTimeScale")
        .method<&BeamEngine::persistentData>("getPersistentData")
        .method<&BeamEngine::setPersistentData>("setPersistentData")
        .method("spawnObject", spawnObject)
        .method<&BeamEngine::vehicle>("getSlot")
        .method<&BeamEngine::slotCount>("getSlotCount")
        .method<&BeamEngine::queueLuaCommand>("queueLuaCommand")
        .getter<&BeamEngine::enabled>("enabled");
    pushPointer(L, &engine);
    lua_setglobal(L, "BeamEngine");

    ClassBuilder<SoundSource>(L, "SFXSource")
        .method<&SoundSource::play>("play")
        .method<&SoundSource::stop>("stop")
        .method<&SoundSource::pause>("pause")
        .method<&SoundSource::isPlaying>("isPlaying")
        .method<&SoundSource::isStopped>("isStopped")
        .method<&SoundSource::isPaused>("isPaused")
        .method<&SoundSource::isValid>("isValid")
        .method("destroy", ignore)
        .method<&SoundSource::setVolume>("setVolume")
        .method<&SoundSource::volume>("getVolume")
        .method<&SoundSource::setPitch>("setPitch")
        .method<&SoundSource::pitch>("getPitch")
        .method<&SoundSource::setPosition>("setPosition")
        .method<&SoundSource::position>("getPosition")
        .method<&SoundSource::setVelocity>("setVelocity")
        .method<&SoundSource::velocity>("getVelocity");
    ClassBuilder<GameHost>(L, "GameEngine")
        .method("executeJS", executeJavaScript)
        .method("createSFXSource", createSoundSource)
        .method("deleteSFXSource", deleteSoundSource);
    pushPointer(L, &engine.host());
    lua_setglobal(L, "gameEngine");

    ClassBuilder<Terrain>(L, "TerrainBlock")
        .method("getTerrainHeight", terrainHeight)
        .method("getTerrainNormal", terrainNormal);
    pushPointer(L, &engine.world().terrain());
    lua_setglobal(L, "terrainBlock");
}

template <auto Function>
struct BodyCaller;

template <class Result, class... Args, Result (BeamObject::*Function)(Args...)>
struct BodyCaller<Function> {
    template <std::size_t... I>
    static int run(lua_State* L, std::index_sequence<I...>)
    {
        BeamObject& body = checkObject<Vehicle>(L, 1).body();
        return pushResult<Result>(L, [&]() -> Result { return (body.*Function)(Stack<Args>::get(L, static_cast<int>(I) + 2)...); });
    }
    static int call(lua_State* L) { return run(L, std::index_sequence_for<Args...>{}); }
};

template <class Result, class... Args, Result (BeamObject::*Function)(Args...) const>
struct BodyCaller<Function> {
    template <std::size_t... I>
    static int run(lua_State* L, std::index_sequence<I...>)
    {
        const BeamObject& body = checkObject<Vehicle>(L, 1).body();
        return pushResult<Result>(L, [&]() -> Result { return (body.*Function)(Stack<Args>::get(L, static_cast<int>(I) + 2)...); });
    }
    static int call(lua_State* L) { return run(L, std::index_sequence_for<Args...>{}); }
};

template <auto Function>
constexpr lua_CFunction onBody = &BodyCaller<Function>::call;

struct BeamHandle {
    Vehicle* vehicle = nullptr;
    int id = -1;

    bool valid() const { return vehicle->body().hasBeam(id); }
    void makeAnisotropic(float spring, float damp, float longBound) { vehicle->body().makeAnisotropic(id, spring, damp, longBound); }
    void makeBounded(float longBound, float shortBound, float limitSpring, float limitDamp, float rebound, float fast, float fastRebound, float split)
    {
        vehicle->body().makeBounded(id, {longBound, shortBound, limitSpring, limitDamp, rebound, fast, fastRebound, split});
    }
    void makePressured(float pressure, float surface, float volume, float maximum) { vehicle->body().makePressured(id, pressure, surface, volume, maximum); }
    void setDeformationTriggerRatio(float ratio) { vehicle->body().setDeformationTriggerRatio(id, ratio); }
};

struct WheelHandle {
    Vehicle* vehicle = nullptr;
    int id = -1;

    bool valid() const { return id >= 0; }
    void addNode(int node) { vehicle->body().addWheelNode(id, node); }
};

float numberAt(lua_State* L, int index, float fallback)
{
    return static_cast<float>(luaL_optnumber(L, index, static_cast<lua_Number>(fallback)));
}

bool truthAt(lua_State* L, int index)
{
    return lua_isnumber(L, index) ? lua_tonumber(L, index) != 0.0 : lua_toboolean(L, index) != 0;
}

int setNode(lua_State* L)
{
    BeamObject& body = checkObject<Vehicle>(L, 1).body();
    const int id = luaL_checkint(L, 2);
    NodeDescription node;
    node.position = checkObject<Vector3>(L, 3);
    node.mass = numberAt(L, 4, 1.0f);
    node.type = luaL_optint(L, 5, 0);
    node.frictionCoefficient = numberAt(L, 6, 1.0f);
    node.firstGroup = luaL_optint(L, 7, kNoCollisionGroup);
    node.selfCollision = truthAt(L, 8);
    node.collision = truthAt(L, 9);
    lua_pushinteger(L, id < 0 ? body.addNode(node) : (body.setNode(id, node), id));
    return 1;
}

int setBeam(lua_State* L)
{
    Vehicle& vehicle = checkObject<Vehicle>(L, 1);
    int id = luaL_checkint(L, 2);
    BeamDescription beam;
    beam.node1 = luaL_checkint(L, 3);
    beam.node2 = luaL_checkint(L, 4);
    beam.strength = numberAt(L, 5, kUnlimited);
    beam.spring = numberAt(L, 6, 0.0f);
    beam.damp = numberAt(L, 7, 0.0f);
    beam.deform = numberAt(L, 8, 0.0f);
    beam.precompression = numberAt(L, 9, 1.0f);
    if (id < 0)
        id = vehicle.body().addBeam(beam);
    else
        vehicle.body().setBeam(id, beam);
    if (id < 0)
        return 0;
    pushCopy(L, BeamHandle{&vehicle, id});
    return 1;
}

int setWheel(lua_State* L)
{
    Vehicle& vehicle = checkObject<Vehicle>(L, 1);
    pushCopy(L, WheelHandle{&vehicle, vehicle.body().addWheel(luaL_checkint(L, 3), luaL_checkint(L, 4), luaL_optint(L, 5, kNoNode))});
    return 1;
}

int getWheel(lua_State* L)
{
    BeamObject& body = checkObject<Vehicle>(L, 1).body();
    const int id = luaL_checkint(L, 2);
    pushPointer(L, id >= 0 && id < body.wheelCount() ? &body.wheel(id) : nullptr);
    return 1;
}

int addRail(lua_State* L)
{
    lua_pushinteger(L, checkObject<Vehicle>(L, 1).body().addRail(truthAt(L, 2)));
    return 1;
}

int addRailLink(lua_State* L)
{
    lua_pushinteger(L, checkObject<Vehicle>(L, 1).body().addRailLink(luaL_checkint(L, 2), luaL_checkint(L, 3), truthAt(L, 4), truthAt(L, 5)));
    return 1;
}

int addSlidenode(lua_State* L)
{
    SlidenodeDescription slidenode;
    slidenode.node = luaL_checkint(L, 2);
    slidenode.rail = luaL_checkint(L, 3);
    slidenode.attached = truthAt(L, 4);
    slidenode.snapToRail = truthAt(L, 5);
    slidenode.tolerance = numberAt(L, 6, 0.0f);
    slidenode.spring = numberAt(L, 7, 0.0f);
    slidenode.strength = numberAt(L, 8, kUnlimited);
    slidenode.capStrength = numberAt(L, 9, slidenode.strength);
    lua_pushinteger(L, checkObject<Vehicle>(L, 1).body().addSlidenode(slidenode));
    return 1;
}

int setCollisionTriangle(lua_State* L)
{
    Vehicle& vehicle = checkObject<Vehicle>(L, 1);
    TriangleDescription triangle;
    triangle.node1 = luaL_checkint(L, 3);
    triangle.node2 = luaL_checkint(L, 4);
    triangle.node3 = luaL_checkint(L, 5);
    triangle.dragCoefficient = numberAt(L, 6, 0.0f);
    triangle.pressure = numberAt(L, 7, -1.0f);
    triangle.pressureGroup = luaL_optint(L, 8, kNoPressureGroup);
    triangle.state = static_cast<TriangleState>(luaL_optint(L, 9, 0));
    triangle.groundModel = vehicle.engine().groundModelIndex(luaL_optstring(L, 10, "asphalt"));
    lua_pushinteger(L, vehicle.body().addTriangle(triangle));
    return 1;
}

int setReferenceNodes(lua_State* L)
{
    ReferenceNodes nodes;
    nodes.reference = luaL_checkint(L, 2);
    nodes.back = luaL_checkint(L, 3);
    nodes.left = luaL_checkint(L, 4);
    nodes.up = luaL_optint(L, 5, nodes.reference);
    nodes.leftCorner = luaL_optint(L, 6, nodes.reference);
    nodes.rightCorner = luaL_optint(L, 7, nodes.reference);
    checkObject<Vehicle>(L, 1).body().setReferenceNodes(nodes);
    return 0;
}

int setExternalCamera(lua_State* L)
{
    const Vector3 offset{numberAt(L, 2, 0.0f), numberAt(L, 3, 0.0f), numberAt(L, 4, 0.0f)};
    checkObject<Vehicle>(L, 1).camera().setExternal(offset, numberAt(L, 5, 6.0f), numberAt(L, 6, 1.5f), numberAt(L, 7, 60.0f));
    return 0;
}

int addInternalCamera(lua_State* L)
{
    lua_pushboolean(L, checkObject<Vehicle>(L, 1).camera().addInternal(luaL_checkint(L, 2), numberAt(L, 3, 75.0f)));
    return 1;
}

int setFlexMesh(lua_State* L)
{
    Vehicle& vehicle = checkObject<Vehicle>(L, 1);
    pushPointer(L, vehicle.flexMesh(vehicle.setFlexMesh(luaL_checkstring(L, 3))));
    return 1;
}

int setProp(lua_State* L)
{
    Vehicle& vehicle = checkObject<Vehicle>(L, 1);
    pushPointer(L, vehicle.prop(vehicle.setProp(luaL_checkstring(L, 3))));
    return 1;
}

int setVolume(lua_State* L)
{
    if (SoundSource* source = toObject<SoundSource>(L, 2))
        source->setVolume(numberAt(L, 3, 0.0f));
    return 0;
}

int setPitch(lua_State* L)
{
    if (SoundSource* source = toObject<SoundSource>(L, 2))
        source->setPitch(numberAt(L, 3, 1.0f));
    return 0;
}

int noForceFeedback(lua_State* L)
{
    lua_pushinteger(L, -1);
    return 1;
}

template <auto Function>
int pushBody(lua_State* L)
{
    const auto value = (checkObject<Vehicle>(L, 1).body().*Function)();
    Stack<std::remove_cv_t<decltype(value)>>::push(L, value);
    return 1;
}

int pushBoundsMinimum(lua_State* L)
{
    pushCopy(L, checkObject<Vehicle>(L, 1).body().bounds().minimum);
    return 1;
}

int pushBoundsMaximum(lua_State* L)
{
    pushCopy(L, checkObject<Vehicle>(L, 1).body().bounds().maximum);
    return 1;
}

int nodePosition(lua_State* L)
{
    const BeamObject& body = checkObject<Vehicle>(L, 1).body();
    const int id = luaL_checkint(L, 2);
    if (!body.hasNode(id))
        return 0;
    pushCopy(L, body.node(id).worldPosition);
    return 1;
}

int pushDebugDrawer(lua_State* L)
{
    pushPointer(L, &checkObject<Vehicle>(L, 1).debugDrawer());
    return 1;
}

int pushMeshes(lua_State* L)
{
    pushPointer(L, checkObject<Vehicle>(L, 1).meshes());
    return 1;
}

int pushCameraRelaxation(lua_State* L)
{
    lua_pushnumber(L, static_cast<lua_Number>(checkObject<Vehicle>(L, 1).camera().relaxation));
    return 1;
}

int setCameraRelaxation(lua_State* L)
{
    checkObject<Vehicle>(L, 1).camera().relaxation = numberAt(L, 2, 3.0f);
    return 0;
}

int pushInternalCameraCount(lua_State* L)
{
    lua_pushinteger(L, checkObject<Vehicle>(L, 1).camera().internalCount());
    return 1;
}

int newParticle(lua_State* L)
{
    pushCopy(L, ParticleData{});
    return 1;
}

void registerVehicleClasses(lua_State* L)
{
    ClassBuilder<ParticleData>(L, "particleData")
        .constructor(newParticle)
        .field<&ParticleData::node>("id1")
        .field<&ParticleData::position>("pos")
        .field<&ParticleData::normal>("normal")
        .field<&ParticleData::nodeVelocity>("nodeVel")
        .field<&ParticleData::perpendicularVelocity>("perpendicularVel")
        .field<&ParticleData::slipVelocity>("slipVel")
        .field<&ParticleData::slipForce>("slipForce")
        .field<&ParticleData::normalForce>("normalForce")
        .field<&ParticleData::depth>("depth")
        .field<&ParticleData::materialId1>("materialID1")
        .field<&ParticleData::materialId2>("materialID2")
        .field<&ParticleData::particleType>("particleType")
        .field<&ParticleData::width>("width")
        .field<&ParticleData::count>("count");

    ClassBuilder<Wheel>(L, "wheelData")
        .field<&Wheel::angularVelocity>("angularVelocity")
        .field<&Wheel::torque>("torque")
        .field<&Wheel::brakingTorque>("brakingTorque")
        .field<&Wheel::lastTorque>("lastTorque");

    ClassBuilder<BeamStatistics>(L, "beamstats")
        .readonly<&BeamStatistics::beamCount>("beam_count")
        .readonly<&BeamStatistics::nodeCount>("node_count")
        .readonly<&BeamStatistics::brokenBeams>("beams_broken")
        .readonly<&BeamStatistics::deformedBeams>("beams_deformed")
        .readonly<&BeamStatistics::wheelCount>("wheel_count")
        .readonly<&BeamStatistics::totalWeight>("total_weight")
        .readonly<&BeamStatistics::wheelWeight>("wheel_weight");

    ClassBuilder<BeamHandle>(L, "beam")
        .method<&BeamHandle::valid>("isValid")
        .method<&BeamHandle::makeAnisotropic>("makeAnisotropic")
        .method<&BeamHandle::makeBounded>("makeBounded")
        .method<&BeamHandle::makePressured>("makePressured")
        .method<&BeamHandle::setDeformationTriggerRatio>("setDeformationTriggerRatio");

    ClassBuilder<WheelHandle>(L, "wheel")
        .method<&WheelHandle::valid>("isValid")
        .method<&WheelHandle::addNode>("addNode");

    ClassBuilder<FlexMesh>(L, "FlexMesh")
        .method<&FlexMesh::addNodeBinding>("addNodeBinding")
        .method<&FlexMesh::setInitialTransformation>("setInitialTransformation")
        .method<&FlexMesh::initialize>("initialize");

    ClassBuilder<SpotLight>(L, "SpotLight")
        .method<&SpotLight::setLightArgs>("setLightArgs")
        .method<&SpotLight::setLightArgs2>("setLightArgs2");

    ClassBuilder<Prop>(L, "prop")
        .method<&Prop::initialize>("initialize")
        .field<&Prop::referenceNode>("nRef")
        .field<&Prop::nodeX>("nX")
        .field<&Prop::nodeY>("nY")
        .field<&Prop::baseTranslation>("baseTranslation")
        .field<&Prop::translation>("translation")
        .field<&Prop::baseRotation>("baseRotation")
        .field<&Prop::rotation>("rotation")
        .field<&Prop::dataValue>("dataValue")
        .getter<&Prop::slot>("slotID")
        .getter<&Prop::light>("light");

    ClassBuilder<MeshContainer>(L, "ResourceContainer")
        .method<&MeshContainer::setAlpha>("setAlpha")
        .method<&MeshContainer::getAlpha>("getAlpha")
        .method<&MeshContainer::getSwitchableMaterial>("getSwitchableMaterial")
        .method<&MeshContainer::getMeshesContainingMaterial>("getMeshesContainingMaterial")
        .method<&MeshContainer::getMeshsMaterials>("getMeshsMaterials")
        .method<&MeshContainer::switchMaterial>("switchMaterial")
        .method<&MeshContainer::resetMaterials>("resetMaterials")
        .method<&MeshContainer::destroyMaterials>("destroyMaterials");

    ClassBuilder<DebugDrawer>(L, "debugdrawer")
        .method<&DebugDrawer::drawLine>("drawLine")
        .method<&DebugDrawer::drawNodeLine>("drawNodeLine")
        .method<&DebugDrawer::drawBeam>("drawBeam")
        .method<&DebugDrawer::drawBeamAlpha>("drawBeamAlpha")
        .method<&DebugDrawer::drawBeamColor>("drawBeamColor")
        .method<&DebugDrawer::drawBeam3d>("drawBeam3d")
        .method<&DebugDrawer::drawBeams>("drawBeams")
        .method<&DebugDrawer::drawColTris>("drawColTris")
        .method<&DebugDrawer::drawSphere>("drawSphere")
        .method<&DebugDrawer::drawNodeSphere>("drawNodeSphere")
        .method<&DebugDrawer::drawText>("drawText")
        .method<&DebugDrawer::drawNodeText>("drawNodeText")
        .method<&DebugDrawer::drawNodeTextWithOffset>("drawNodeTextWithOffset")
        .method<&DebugDrawer::drawNodeNumbers>("drawNodeNumbers")
        .method<&DebugDrawer::showDebug>("showDebug")
        .field<&DebugDrawer::lastFocusPos>("lastFocusPos")
        .field<&DebugDrawer::drawTerrainDebug>("drawTerrainDebug")
        .field<&DebugDrawer::drawCollisionTris>("drawCollisionTris");
}

void registerVehicleObject(lua_State* L)
{
    ClassBuilder<Vehicle>(L, "BeamObject")
        .method("setNode", setNode)
        .method("setNodeMass", onBody<&BeamObject::setNodeMass>)
        .method("setNodeMaterial", onBody<&BeamObject::setNodeMaterial>)
        .method("setNodePair", onBody<&BeamObject::setNodePair>)
        .method("getNodePosition", nodePosition)
        .method("setBeam", setBeam)
        .method("setBeamSpringDamp", onBody<&BeamObject::setBeamSpringDamp>)
        .method("setBeamPressureRel", onBody<&BeamObject::setBeamPressure>)
        .method("setBeamLength", onBody<&BeamObject::setBeamLength>)
        .method("setBeamLengthRefRatio", onBody<&BeamObject::setBeamLengthReferenceRatio>)
        .method("breakBeam", onBody<&BeamObject::breakBeam>)
        .method("beamIsBroken", onBody<&BeamObject::beamIsBroken>)
        .method("getBeamForce", onBody<&BeamObject::beamForce>)
        .method("getBeamLength", onBody<&BeamObject::beamLength>)
        .method("getBeamRefLength", onBody<&BeamObject::beamReferenceLength>)
        .method("getBeamRestLength", onBody<&BeamObject::beamRestLength>)
        .method("getBeamLengthRestRatio", onBody<&BeamObject::beamLengthRestRatio>)
        .method("getBeamLengthRefRatio", onBody<&BeamObject::beamLengthReferenceRatio>)
        .method("getBeamCurLengthRefRatio", onBody<&BeamObject::beamCurrentLengthReferenceRatio>)
        .method("getHydroDisplacement", onBody<&BeamObject::hydroDisplacement>)
        .method("getHydroDisplacementFrom", onBody<&BeamObject::hydroDisplacementFrom>)
        .method("setCollisionTriangle", setCollisionTriangle)
        .method("breakCollisionTriangle", onBody<&BeamObject::breakTriangle>)
        .method("getTriangleCount", onBody<&BeamObject::triangleCount>)
        .method("setGroupPressure", onBody<&BeamObject::setGroupPressure>)
        .method("deflatePressureGroup", onBody<&BeamObject::deflatePressureGroup>)
        .method("addRail", addRail)
        .method("addRailLink", addRailLink)
        .method("breakRails", onBody<&BeamObject::breakRails>)
        .method("addSlidenode", addSlidenode)
        .method("attachSlidenode", onBody<&BeamObject::attachSlidenode>)
        .method("detachSlidenode", onBody<&BeamObject::detachSlidenode>)
        .method("setWheel", setWheel)
        .method("getWheel", getWheel)
        .method("applyForce", onBody<&BeamObject::applyForce>)
        .method("applyTorque", onBody<&BeamObject::applyTorque>)
        .method("getNodeForce", onBody<&BeamObject::nodeForceTowards>)
        .method("getNodeForceOnBeamDir", onBody<&BeamObject::nodeForceAlongBeam>)
        .method("getNodeVelocity", onBody<&BeamObject::nodeVelocityTowards>)
        .method("inWater", onBody<&BeamObject::inWater>)
        .method("setGravity", onBody<&BeamObject::setGravity>)
        .method("setWind", onBody<&BeamObject::setWind>)
        .method("setWaterFlow", onBody<&BeamObject::setWaterFlow>)
        .method("getPosition", onBody<&BeamObject::referencePosition>)
        .method("getVelocity", onBody<&BeamObject::velocity>)
        .method("getDirection", onBody<&BeamObject::heading>)
        .method("getDirectionVector", onBody<&BeamObject::direction>)
        .method("getDirectionVectorUp", onBody<&BeamObject::directionUp>)
        .method("calcCenterOfGravity", onBody<&BeamObject::centerOfGravity>)
        .method("calcBeamStats", onBody<&BeamObject::statistics>)
        .method("setReferenceNodes", setReferenceNodes)
        .method("setExternalCamera", setExternalCamera)
        .method("addInternalCamera", addInternalCamera)
        .method("setFlexmesh", setFlexMesh)
        .method<&Vehicle::flexMesh>("getFlexmesh")
        .method("setProp", setProp)
        .method<&Vehicle::prop>("getProp")
        .method<&Vehicle::breakMeshes>("breakMeshes")
        .method<&Vehicle::finishLoading>("finishLoading")
        .method<&Vehicle::requestReset>("requestReset")
        .method<&Vehicle::queueLuaCommand>("queueLuaCommand")
        .method<&Vehicle::setPersistentData>("setPersistentData")
        .method<&Vehicle::addParticle>("addParticle")
        .method<&Vehicle::attachSound>("attachSFXNode")
        .method<&Vehicle::playSoundOnce>("playSFXOnce")
        .method<&Vehicle::executeJavaScript>("executeJS")
        .method("setVolume", setVolume)
        .method("setPitch", setPitch)
        .method("setupForceFeedback", noForceFeedback)
        .method("sendForceFeedback", ignore)
        .method("getForceFeedbackConfig", ignore)
        .method("setDebugString", ignore)
        .field<&Vehicle::activationMode>("activationMode")
        .field<&Vehicle::slipTireMarkThreshold>("slipTireMarkThreshold")
        .getter("node_count", pushBody<&BeamObject::nodeCount>)
        .getter("beam_count", pushBody<&BeamObject::beamCount>)
        .getter("wheel_count", pushBody<&BeamObject::wheelCount>)
        .getter<&Vehicle::flexMeshCount>("flexmesh_count")
        .getter<&Vehicle::propCount>("prop_count")
        .getter("internal_camera_count", pushInternalCameraCount)
        .getter("boundingBoxMin", pushBoundsMinimum)
        .getter("boundingBoxMax", pushBoundsMaximum)
        .getter("debugDrawProxy", pushDebugDrawer)
        .getter("mesh", pushMeshes)
        .getter("camRelaxation", pushCameraRelaxation)
        .setter("camRelaxation", setCameraRelaxation);
}

}

void registerVehicle(LuaState& state, Vehicle& vehicle)
{
    lua_State* L = state.handle();
    registerMath(L);
    registerCommon(L);
    registerSocket(L);
    registerEngineClasses(L, vehicle.engine());
    registerVehicleClasses(L);
    registerVehicleObject(L);
    pushPointer(L, &vehicle);
    lua_setglobal(L, "obj");
}

void registerSystem(LuaState& state, BeamEngine& engine)
{
    lua_State* L = state.handle();
    registerMath(L);
    registerCommon(L);
    registerSocket(L);
    registerEngineClasses(L, engine);
    registerVehicleClasses(L);
    registerVehicleObject(L);
}

}
