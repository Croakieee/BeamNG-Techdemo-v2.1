#include "physics/beam.h"
#include "physics/vector3.h"
#include "platform/file_system.h"
#include "platform/log.h"
#include "scripting/bindings.h"
#include "vehicle/prop.h"
#include "vehicle/vehicle.h"

#include <chrono>
#include <cstdio>
#include <limits>
#include <string>
#include <vector>

namespace beamng::script {

namespace {

constexpr int kHydroBeam = 5;
constexpr int kSupportBeam = 6;
constexpr int kBeamTypeCount = 6;

struct FileSystem {};

struct DirectoryListing {
    std::vector<std::string> names;
    std::size_t next = 0;

    std::optional<std::string> nextFileName()
    {
        if (next >= names.size())
            return std::nullopt;
        return names[next++];
    }
};

class HighPerformanceTimer {
public:
    void reset() { start_ = Clock::now(); }
    double elapsed() const { return std::chrono::duration<double, std::milli>(Clock::now() - start_).count(); }
    double stop() { return elapsed(); }
    double stopAndReset()
    {
        const double value = elapsed();
        reset();
        return value;
    }

private:
    using Clock = std::chrono::steady_clock;
    Clock::time_point start_ = Clock::now();
};

struct Settings {
    float gravity = -9.81f;
    float spawnScale = 1.0f;
    int maximumSteps = 80;
    bool fpsRealtime = false;
    bool debug = false;
    bool socketEnabled = true;
};

struct LuaTools {};

template <class T>
int destroyObject(lua_State* L)
{
    delete toObject<T>(L, 1);
    *static_cast<T**>(lua_touserdata(L, 1)) = nullptr;
    return 0;
}

int directoryExists(lua_State* L)
{
    lua_pushinteger(L, files::directoryExists(luaL_checkstring(L, 2)) ? 1 : 0);
    return 1;
}

int fileExists(lua_State* L)
{
    lua_pushinteger(L, files::fileExists(luaL_checkstring(L, 2)) ? 1 : 0);
    return 1;
}

int openDirectory(lua_State* L)
{
    const std::string path = luaL_checkstring(L, 2);
    if (!files::directoryExists(path))
        return 0;
    pushPointer(L, new DirectoryListing{files::listDirectory(path)});
    return 1;
}

int closeDirectory(lua_State*)
{
    return 0;
}

int newTimer(lua_State* L)
{
    pushPointer(L, new HighPerformanceTimer);
    return 1;
}

std::string messageFrom(lua_State* L)
{
    std::string message;
    const int count = lua_gettop(L);
    for (int i = 1; i <= count; ++i) {
        lua_getglobal(L, "tostring");
        lua_pushvalue(L, i);
        lua_call(L, 1, 1);
        if (i > 1)
            message += '\t';
        if (const char* text = lua_tostring(L, -1))
            message += text;
        lua_pop(L, 1);
    }
    return message;
}

template <log::Level level>
int writeLog(lua_State* L)
{
    log::write(level, messageFrom(L));
    return 0;
}

int logWithoutNewLine(lua_State* L)
{
    log::write(log::Level::Always, messageFrom(L), false);
    return 0;
}

int setLogLevel(lua_State* L)
{
    log::setLevel(static_cast<log::Level>(luaL_checkint(L, 1)));
    return 0;
}

int identity(lua_State* L)
{
    lua_settop(L, 1);
    return 1;
}

int ignore(lua_State*)
{
    return 0;
}

int memoryUsage(lua_State* L)
{
    lua_pushinteger(L, lua_gc(L, LUA_GCCOUNT, 0));
    return 1;
}

int colorToHex(lua_State* L)
{
    char text[16];
    std::snprintf(text, sizeof text, "%02x%02x%02x%02x", luaL_checkint(L, 2) & 255, luaL_checkint(L, 3) & 255,
                  luaL_checkint(L, 4) & 255, luaL_optint(L, 5, 255) & 255);
    lua_pushstring(L, text);
    return 1;
}

int emptyTable(lua_State* L)
{
    lua_newtable(L);
    return 1;
}

int dumpTableToFile(lua_State* L)
{
    lua_getglobal(L, "dumps");
    lua_pushvalue(L, 1);
    lua_call(L, 1, 1);
    const char* text = lua_tostring(L, -1);
    lua_pushboolean(L, files::writeFile(luaL_checkstring(L, 3), text ? text : ""));
    return 1;
}

void addAlias(lua_State* L, const char* library, const char* name, const char* existing)
{
    lua_getglobal(L, library);
    lua_getfield(L, -1, existing);
    lua_setfield(L, -2, name);
    lua_pop(L, 1);
}

void setNumber(lua_State* L, const char* name, double value)
{
    lua_pushnumber(L, value);
    lua_setglobal(L, name);
}

}

void registerCommon(lua_State* L)
{
    ClassBuilder<DirectoryListing>(L, "FSDirectory")
        .method<&DirectoryListing::nextFileName>("getNextFilename")
        .metamethod("__gc", destroyObject<DirectoryListing>);
    ClassBuilder<FileSystem>(L, "FileSystem")
        .method("directoryExists", directoryExists)
        .method("fileExists", fileExists)
        .method("openDirectory", openDirectory)
        .method("closeDirectory", closeDirectory);
    setGlobal(L, "FS", FileSystem{});

    ClassBuilder<HighPerformanceTimer>(L, "HighPerfTimer")
        .constructor(newTimer)
        .method<&HighPerformanceTimer::elapsed>("getTime")
        .method<&HighPerformanceTimer::stop>("stop")
        .method<&HighPerformanceTimer::reset>("reset")
        .method<&HighPerformanceTimer::stopAndReset>("stopAndReset")
        .metamethod("__gc", destroyObject<HighPerformanceTimer>);

    ClassBuilder<Settings>(L, "SettingsData")
        .field<&Settings::gravity>("gravity")
        .field<&Settings::spawnScale>("spawnScale")
        .field<&Settings::maximumSteps>("max_step")
        .field<&Settings::fpsRealtime>("fpsRealtime")
        .field<&Settings::debug>("debug")
        .field<&Settings::socketEnabled>("socketEnabled");
    static Settings shared;
    pushPointer(L, &shared);
    lua_setglobal(L, "Settings");

    ClassBuilder<LuaTools>(L, "LuaTools")
        .method("enableStackTraceFile", ignore)
        .method("getMemoryUsageKB", memoryUsage)
        .method("colorToHex", colorToHex)
        .method("getSimobjectFieldList", emptyTable)
        .method("findObjectByNameAsTable", ignore);
    setGlobal(L, "Lua", LuaTools{});

    lua_register(L, "float3_2_Vector3", identity);
    lua_register(L, "dumpTableToFile", dumpTableToFile);
    lua_register(L, "logAlwaysNoNewline", logWithoutNewLine);
    lua_register(L, "setLogLevel", setLogLevel);
    lua_register(L, "logAlways", writeLog<log::Level::Always>);
    lua_register(L, "logError", writeLog<log::Level::Error>);
    lua_register(L, "logWarn", writeLog<log::Level::Warning>);
    lua_register(L, "logInfo", writeLog<log::Level::Info>);
    lua_register(L, "logDebug", writeLog<log::Level::Debug>);

    addAlias(L, "string", "gfind", "gmatch");
    addAlias(L, "math", "mod", "fmod");

    setNumber(L, "NORMALTYPE", 0);
    setNumber(L, "NODE_FIXED", 1);
    setNumber(L, "NONCOLLIDABLE", 2);
    setNumber(L, "BEAM_ANISOTROPIC", static_cast<int>(BeamType::Anisotropic));
    setNumber(L, "BEAM_BOUNDED", static_cast<int>(BeamType::Bounded));
    setNumber(L, "BEAM_PRESSURED", static_cast<int>(BeamType::Pressured));
    setNumber(L, "BEAM_BROKEN", static_cast<int>(BeamType::Broken));
    setNumber(L, "BEAM_HYDRO", kHydroBeam);
    setNumber(L, "BEAM_SUPPORT", kSupportBeam);
    setNumber(L, "BEAM_TYPE_MAX", kBeamTypeCount);
    setNumber(L, "GFX_SIGNAL_LEFT", 1);
    setNumber(L, "GFX_SIGNAL_RIGHT", 2);
    setNumber(L, "GFX_HEADLIGHT", 4);
    setNumber(L, "GFX_BRAKELIGHT", 8);
    setNumber(L, "GFX_RUNNINGLIGHT", 16);
    setNumber(L, "GFX_REVERSELIGHT", 32);
    setNumber(L, "GFX_SIGNAL_HAZARD", 64);
    setNumber(L, "FLT_MAX", static_cast<double>(std::numeric_limits<float>::max()));
    setNumber(L, "MINUS_FLT_MAX", -static_cast<double>(std::numeric_limits<float>::max()));
    setNumber(L, "LOG_DEBUG", static_cast<int>(log::Level::Debug));
    setNumber(L, "LOG_INFO", static_cast<int>(log::Level::Info));
    setNumber(L, "LOG_WARN", static_cast<int>(log::Level::Warning));
    setNumber(L, "LOG_ERROR", static_cast<int>(log::Level::Error));
    setNumber(L, "LOG_ALWAYS", static_cast<int>(log::Level::Always));
    setNumber(L, "RESET_PHYSICS", kResetPhysics);
    setNumber(L, "RESET_COMPLETELY", kResetCompletely);
}

}
