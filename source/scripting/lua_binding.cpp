#include "scripting/lua_binding.h"

namespace beamng::script {

namespace {

constexpr int kMethodsUpvalue = 1;
constexpr int kAccessorsUpvalue = 2;

}

int classIndex(lua_State* L)
{
    lua_pushvalue(L, 2);
    lua_rawget(L, lua_upvalueindex(kMethodsUpvalue));
    if (!lua_isnil(L, -1))
        return 1;
    lua_pop(L, 1);
    lua_pushvalue(L, 2);
    lua_rawget(L, lua_upvalueindex(kAccessorsUpvalue));
    if (lua_isnil(L, -1))
        return 1;
    lua_pushvalue(L, 1);
    lua_call(L, 1, 1);
    return 1;
}

int classNewIndex(lua_State* L)
{
    lua_pushvalue(L, 2);
    lua_rawget(L, lua_upvalueindex(kMethodsUpvalue));
    if (lua_isnil(L, -1))
        return luaL_error(L, "property '%s' cannot be assigned", lua_tostring(L, 2));
    lua_pushvalue(L, 1);
    lua_pushvalue(L, 3);
    lua_call(L, 2, 0);
    return 0;
}

void beginClass(lua_State* L, const char* name, void* key)
{
    lua_newtable(L);
    lua_pushlightuserdata(L, key);
    lua_pushvalue(L, -2);
    lua_rawset(L, LUA_REGISTRYINDEX);

    lua_newtable(L);
    lua_pushvalue(L, -1);
    lua_setglobal(L, name);

    lua_newtable(L);
    lua_newtable(L);
}

void endClass(lua_State* L)
{
    lua_pushvalue(L, -1);
    lua_pushcclosure(L, classNewIndex, 1);
    lua_setfield(L, -5, "__newindex");
    lua_pushvalue(L, -3);
    lua_pushvalue(L, -3);
    lua_pushcclosure(L, classIndex, 2);
    lua_setfield(L, -5, "__index");
    lua_pop(L, 4);
}

}
