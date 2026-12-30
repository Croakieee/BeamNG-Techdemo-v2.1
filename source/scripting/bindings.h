#pragma once

#include "scripting/lua_state.h"

namespace beamng {

class BeamEngine;
class Vehicle;

namespace script {

void registerMath(lua_State* L);
void registerCommon(lua_State* L);
void registerSocket(lua_State* L);
void registerVehicle(LuaState& state, Vehicle& vehicle);
void registerSystem(LuaState& state, BeamEngine& engine);

}

}
