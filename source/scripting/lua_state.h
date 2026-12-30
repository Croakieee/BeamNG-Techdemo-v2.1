#pragma once

#include "scripting/lua_binding.h"

#include <string>

namespace beamng::script {

class LuaState {
public:
    explicit LuaState(std::string name);
    ~LuaState();
    LuaState(const LuaState&) = delete;
    LuaState& operator=(const LuaState&) = delete;

    lua_State* handle() const { return L_; }
    const std::string& name() const { return name_; }

    bool runFile(const std::string& path);
    bool runString(const std::string& code);
    std::optional<std::string> evaluate(const std::string& code);
    void collectGarbage();
    int memoryUsageKB() const;

    bool finishCall(int argumentCount, int resultCount = 0);

private:
    static int traceback(lua_State* L);

    lua_State* L_ = nullptr;
    std::string name_;
};

class LuaFunction {
public:
    LuaFunction() = default;
    void bind(LuaState& state, const char* name);
    explicit operator bool() const { return reference_ != LUA_NOREF; }

    template <class... Args>
    bool operator()(const Args&... args) const
    {
        if (reference_ == LUA_NOREF)
            return false;
        lua_State* L = state_->handle();
        lua_rawgeti(L, LUA_REGISTRYINDEX, reference_);
        (Stack<Args>::push(L, args), ...);
        return state_->finishCall(static_cast<int>(sizeof...(Args)));
    }

private:
    LuaState* state_ = nullptr;
    int reference_ = LUA_NOREF;
};

}
