#include "scripting/lua_state.h"

#include "platform/file_system.h"
#include "platform/log.h"

#include <utility>

namespace beamng::script {

namespace {

int openFile(lua_State* L)
{
    const int given = lua_gettop(L);
    const std::string path = luaL_checkstring(L, 1);
    const std::string mode = luaL_optstring(L, 2, "r");
    const std::string actual = mode[0] == 'r' ? files::readablePath(path) : files::writablePath(path);
    lua_pushvalue(L, lua_upvalueindex(1));
    lua_pushlstring(L, actual.data(), actual.size());
    lua_pushlstring(L, mode.data(), mode.size());
    lua_call(L, 2, LUA_MULTRET);
    return lua_gettop(L) - given;
}

void redirectFiles(lua_State* L)
{
    lua_getglobal(L, "io");
    lua_getfield(L, -1, "open");
    lua_pushcclosure(L, openFile, 1);
    lua_setfield(L, -2, "open");
    lua_pop(L, 1);
}

}

LuaState::LuaState(std::string name)
    : L_(luaL_newstate()), name_(std::move(name))
{
    luaL_openlibs(L_);
    redirectFiles(L_);
}

LuaState::~LuaState()
{
    lua_close(L_);
}

int LuaState::traceback(lua_State* L)
{
    if (!lua_isstring(L, 1))
        return 1;
    luaL_traceback(L, L, lua_tostring(L, 1), 1);
    return 1;
}

bool LuaState::finishCall(int argumentCount, int resultCount)
{
    const int handler = lua_gettop(L_) - argumentCount;
    lua_pushcfunction(L_, traceback);
    lua_insert(L_, handler);
    const bool succeeded = lua_pcall(L_, argumentCount, resultCount, handler) == 0;
    lua_remove(L_, handler);
    if (!succeeded) {
        const char* message = lua_tostring(L_, -1);
        log::error(name_ + ": " + (message ? message : "unknown Lua error"));
        lua_pop(L_, 1);
    }
    return succeeded;
}

bool LuaState::runFile(const std::string& path)
{
    if (luaL_loadfile(L_, path.c_str()) != 0) {
        log::error(name_ + ": " + lua_tostring(L_, -1));
        lua_pop(L_, 1);
        return false;
    }
    return finishCall(0);
}

bool LuaState::runString(const std::string& code)
{
    if (luaL_loadbuffer(L_, code.data(), code.size(), code.c_str()) != 0) {
        log::error(name_ + ": " + lua_tostring(L_, -1));
        lua_pop(L_, 1);
        return false;
    }
    return finishCall(0);
}

std::optional<std::string> LuaState::evaluate(const std::string& code)
{
    if (luaL_loadbuffer(L_, code.data(), code.size(), code.c_str()) != 0) {
        log::error(name_ + ": " + lua_tostring(L_, -1));
        lua_pop(L_, 1);
        return std::nullopt;
    }
    if (!finishCall(0, 1))
        return std::nullopt;
    const char* text = lua_tostring(L_, -1);
    std::optional<std::string> result;
    if (text)
        result = text;
    lua_pop(L_, 1);
    return result;
}

void LuaState::collectGarbage()
{
    lua_gc(L_, LUA_GCSTEP, 0);
}

int LuaState::memoryUsageKB() const
{
    return lua_gc(L_, LUA_GCCOUNT, 0);
}

void LuaFunction::bind(LuaState& state, const char* name)
{
    lua_State* L = state.handle();
    state_ = &state;
    if (reference_ != LUA_NOREF)
        luaL_unref(L, LUA_REGISTRYINDEX, reference_);
    reference_ = LUA_NOREF;
    lua_getglobal(L, name);
    if (lua_isfunction(L, -1)) {
        reference_ = luaL_ref(L, LUA_REGISTRYINDEX);
        return;
    }
    lua_pop(L, 1);
    log::warning(std::string("Lua function '") + name + "' not found.");
}

}
