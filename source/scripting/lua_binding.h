#pragma once

#include <lua.hpp>

#include <cstring>
#include <new>
#include <optional>
#include <string>
#include <tuple>
#include <type_traits>
#include <utility>

namespace beamng::script {

template <class T>
struct ClassTag {
    static inline char key = 0;
};

template <class T>
struct Boxed {
    T* pointer = nullptr;
    alignas(16) unsigned char storage[sizeof(T)];
};

template <class T>
void attachMetatable(lua_State* L)
{
    lua_pushlightuserdata(L, &ClassTag<T>::key);
    lua_rawget(L, LUA_REGISTRYINDEX);
    lua_setmetatable(L, -2);
}

template <class T>
T* toObject(lua_State* L, int index)
{
    if (lua_type(L, index) != LUA_TUSERDATA || !lua_getmetatable(L, index))
        return nullptr;
    lua_pushlightuserdata(L, &ClassTag<T>::key);
    lua_rawget(L, LUA_REGISTRYINDEX);
    const bool matches = lua_rawequal(L, -1, -2) != 0;
    lua_pop(L, 2);
    return matches ? *static_cast<T**>(lua_touserdata(L, index)) : nullptr;
}

template <class T>
T& checkObject(lua_State* L, int index)
{
    T* object = toObject<T>(L, index);
    if (!object)
        luaL_argerror(L, index, "wrong object type");
    return *object;
}

template <class T>
void pushPointer(lua_State* L, T* object)
{
    if (!object) {
        lua_pushnil(L);
        return;
    }
    *static_cast<T**>(lua_newuserdata(L, sizeof(T*))) = object;
    attachMetatable<T>(L);
}

template <class T>
void pushCopy(lua_State* L, const T& value)
{
    static_assert(std::is_trivially_destructible_v<T>);
    auto* boxed = static_cast<Boxed<T>*>(lua_newuserdata(L, sizeof(Boxed<T>)));
    boxed->pointer = new (boxed->storage) T(value);
    attachMetatable<T>(L);
}

template <class T, class = void>
struct Stack {
    using Plain = std::remove_cv_t<std::remove_reference_t<T>>;
    static Plain& get(lua_State* L, int index) { return checkObject<Plain>(L, index); }
    static void push(lua_State* L, const Plain& value) { pushCopy<Plain>(L, value); }
};

template <class T>
struct Stack<T*> {
    static T* get(lua_State* L, int index) { return lua_isnoneornil(L, index) ? nullptr : &checkObject<std::remove_const_t<T>>(L, index); }
    static void push(lua_State* L, T* value) { pushPointer(L, value); }
};

template <class T>
struct Stack<T, std::enable_if_t<std::is_arithmetic_v<std::remove_cv_t<std::remove_reference_t<T>>>>> {
    using Plain = std::remove_cv_t<std::remove_reference_t<T>>;
    static Plain get(lua_State* L, int index)
    {
        if constexpr (std::is_same_v<Plain, bool>) {
            return lua_toboolean(L, index) != 0;
        } else if constexpr (std::is_integral_v<Plain>) {
            if (lua_isboolean(L, index))
                return static_cast<Plain>(lua_toboolean(L, index));
            return static_cast<Plain>(luaL_checkinteger(L, index));
        } else {
            return static_cast<Plain>(luaL_checknumber(L, index));
        }
    }
    static void push(lua_State* L, Plain value)
    {
        if constexpr (std::is_same_v<Plain, bool>)
            lua_pushboolean(L, value);
        else
            lua_pushnumber(L, static_cast<lua_Number>(value));
    }
};

template <>
struct Stack<const char*> {
    static const char* get(lua_State* L, int index) { return lua_isnoneornil(L, index) ? "" : luaL_checkstring(L, index); }
    static void push(lua_State* L, const char* value) { lua_pushstring(L, value); }
};

struct StringStack {
    static std::string get(lua_State* L, int index)
    {
        if (lua_isnoneornil(L, index))
            return {};
        std::size_t size = 0;
        const char* text = luaL_checklstring(L, index, &size);
        return std::string(text, size);
    }
    static void push(lua_State* L, const std::string& value) { lua_pushlstring(L, value.data(), value.size()); }
};

template <>
struct Stack<std::string> : StringStack {};
template <>
struct Stack<const std::string&> : StringStack {};

template <class T>
struct Stack<std::optional<T>> {
    static std::optional<T> get(lua_State* L, int index)
    {
        if (lua_isnoneornil(L, index))
            return std::nullopt;
        return Stack<T>::get(L, index);
    }
    static void push(lua_State* L, const std::optional<T>& value)
    {
        if (value)
            Stack<T>::push(L, *value);
        else
            lua_pushnil(L);
    }
};

template <class Result, class Invoke>
int pushResult(lua_State* L, Invoke&& invoke)
{
    if constexpr (std::is_void_v<Result>) {
        invoke();
        return 0;
    } else {
        Stack<Result>::push(L, invoke());
        return 1;
    }
}

template <auto Function, class Signature = decltype(Function)>
struct Caller;

template <auto Function, class Class, class Result, class... Args>
struct Caller<Function, Result (Class::*)(Args...)> {
    template <std::size_t... I>
    static int run(lua_State* L, std::index_sequence<I...>)
    {
        Class& self = checkObject<Class>(L, 1);
        return pushResult<Result>(L, [&]() -> Result { return (self.*Function)(Stack<Args>::get(L, static_cast<int>(I) + 2)...); });
    }
    static int call(lua_State* L) { return run(L, std::index_sequence_for<Args...>{}); }
};

template <auto Function, class Class, class Result, class... Args>
struct Caller<Function, Result (Class::*)(Args...) const> {
    template <std::size_t... I>
    static int run(lua_State* L, std::index_sequence<I...>)
    {
        const Class& self = checkObject<Class>(L, 1);
        return pushResult<Result>(L, [&]() -> Result { return (self.*Function)(Stack<Args>::get(L, static_cast<int>(I) + 2)...); });
    }
    static int call(lua_State* L) { return run(L, std::index_sequence_for<Args...>{}); }
};

template <auto Function, class Result, class... Args>
struct Caller<Function, Result (*)(Args...)> {
    template <std::size_t... I>
    static int run(lua_State* L, std::index_sequence<I...>)
    {
        return pushResult<Result>(L, [&]() -> Result { return Function(Stack<Args>::get(L, static_cast<int>(I) + 1)...); });
    }
    static int call(lua_State* L) { return run(L, std::index_sequence_for<Args...>{}); }
};

template <auto Function>
constexpr lua_CFunction wrap = &Caller<Function>::call;

template <auto Member>
struct Field;

template <class Class, class Value, Value Class::*Member>
struct Field<Member> {
    static int get(lua_State* L)
    {
        Stack<Value>::push(L, checkObject<Class>(L, 1).*Member);
        return 1;
    }
    static int set(lua_State* L)
    {
        checkObject<Class>(L, 1).*Member = Stack<Value>::get(L, 2);
        return 0;
    }
};

int classIndex(lua_State* L);
int classNewIndex(lua_State* L);
void beginClass(lua_State* L, const char* name, void* key);
void endClass(lua_State* L);

template <class T>
class ClassBuilder {
public:
    ClassBuilder(lua_State* L, const char* name)
        : L_(L)
    {
        beginClass(L, name, &ClassTag<T>::key);
    }
    ~ClassBuilder() { endClass(L_); }
    ClassBuilder(const ClassBuilder&) = delete;
    ClassBuilder& operator=(const ClassBuilder&) = delete;

    ClassBuilder& method(const char* name, lua_CFunction function) { return store(kMethods, name, function); }
    template <auto Function>
    ClassBuilder& method(const char* name) { return method(name, wrap<Function>); }
    ClassBuilder& metamethod(const char* name, lua_CFunction function) { return store(kMetatable, name, function); }
    ClassBuilder& getter(const char* name, lua_CFunction function) { return store(kGetters, name, function); }
    template <auto Function>
    ClassBuilder& getter(const char* name) { return getter(name, wrap<Function>); }
    ClassBuilder& setter(const char* name, lua_CFunction function) { return store(kSetters, name, function); }
    template <auto Member>
    ClassBuilder& field(const char* name)
    {
        store(kGetters, name, &Field<Member>::get);
        return store(kSetters, name, &Field<Member>::set);
    }
    template <auto Member>
    ClassBuilder& readonly(const char* name) { return store(kGetters, name, &Field<Member>::get); }
    template <auto Get, auto Set>
    ClassBuilder& property(const char* name)
    {
        store(kGetters, name, wrap<Get>);
        return store(kSetters, name, wrap<Set>);
    }
    ClassBuilder& constructor(lua_CFunction function)
    {
        lua_newtable(L_);
        lua_pushcfunction(L_, function);
        lua_setfield(L_, -2, "__call");
        lua_setmetatable(L_, kMethods - 1);
        return *this;
    }

private:
    static constexpr int kMetatable = -4;
    static constexpr int kMethods = -3;
    static constexpr int kGetters = -2;
    static constexpr int kSetters = -1;

    ClassBuilder& store(int table, const char* name, lua_CFunction function)
    {
        lua_pushcfunction(L_, function);
        lua_setfield(L_, table - 1, name);
        return *this;
    }

    lua_State* L_;
};

template <class T>
void setGlobal(lua_State* L, const char* name, const T& value)
{
    Stack<T>::push(L, value);
    lua_setglobal(L, name);
}

template <auto Function>
void setGlobalFunction(lua_State* L, const char* name)
{
    lua_pushcfunction(L, wrap<Function>);
    lua_setglobal(L, name);
}

}
