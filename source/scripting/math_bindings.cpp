#include "physics/matrix3.h"
#include "physics/quaternion.h"
#include "physics/vector3.h"
#include "scripting/bindings.h"
#include "vehicle/prop.h"

#include <cmath>
#include <cstdio>

namespace beamng::script {

namespace {

constexpr float kDegrees = 3.1415927f / 180.0f;
constexpr float kParallelLimit = 1.0e-12f;

int newVector(lua_State* L)
{
    Vector3 value;
    if (const Vector3* other = toObject<Vector3>(L, 2)) {
        value = *other;
    } else {
        value.x = static_cast<float>(luaL_optnumber(L, 2, 0.0));
        value.y = static_cast<float>(luaL_optnumber(L, 3, 0.0));
        value.z = static_cast<float>(luaL_optnumber(L, 4, 0.0));
    }
    pushCopy(L, value);
    return 1;
}

int newQuaternion(lua_State* L)
{
    const float halfAngle = static_cast<float>(luaL_checknumber(L, 2)) * kDegrees * 0.5f;
    const Vector3 axis = checkObject<Vector3>(L, 3) * std::sin(halfAngle);
    pushCopy(L, Quaternion{axis.x, axis.y, axis.z, std::cos(halfAngle)});
    return 1;
}

int newColor(lua_State* L)
{
    pushCopy(L, Color{luaL_checkint(L, 2), luaL_checkint(L, 3), luaL_checkint(L, 4), luaL_optint(L, 5, 255)});
    return 1;
}

int vectorLength(lua_State* L)
{
    lua_pushnumber(L, static_cast<lua_Number>(length(checkObject<Vector3>(L, 1))));
    return 1;
}

int vectorScale(lua_State* L)
{
    Vector3& self = checkObject<Vector3>(L, 1);
    self = self * static_cast<float>(luaL_checknumber(L, 2));
    return 0;
}

int vectorScaleCopy(lua_State* L)
{
    pushCopy(L, checkObject<Vector3>(L, 1) * static_cast<float>(luaL_checknumber(L, 2)));
    return 1;
}

int vectorNormalize(lua_State* L)
{
    Vector3& self = checkObject<Vector3>(L, 1);
    self = normalized(self);
    lua_settop(L, 1);
    return 1;
}

int vectorCross(lua_State* L)
{
    pushCopy(L, cross(checkObject<Vector3>(L, 1), checkObject<Vector3>(L, 2)));
    return 1;
}

int vectorToRadians(lua_State* L)
{
    pushCopy(L, checkObject<Vector3>(L, 1) * kDegrees);
    return 1;
}

int vectorDistance(lua_State* L)
{
    lua_pushnumber(L, static_cast<lua_Number>(length(checkObject<Vector3>(L, 1) - checkObject<Vector3>(L, 2))));
    return 1;
}

int vectorPerpendicular(lua_State* L)
{
    const Vector3& self = checkObject<Vector3>(L, 1);
    Vector3 side{0.0f, self.z, -self.y};
    if (lengthSquared(side) < kParallelLimit)
        side = {-self.z, 0.0f, self.x};
    pushCopy(L, normalized(side));
    return 1;
}

int vectorAdd(lua_State* L)
{
    pushCopy(L, checkObject<Vector3>(L, 1) + checkObject<Vector3>(L, 2));
    return 1;
}

int vectorSubtract(lua_State* L)
{
    pushCopy(L, checkObject<Vector3>(L, 1) - checkObject<Vector3>(L, 2));
    return 1;
}

int vectorNegate(lua_State* L)
{
    pushCopy(L, checkObject<Vector3>(L, 1) * -1.0f);
    return 1;
}

int vectorMultiply(lua_State* L)
{
    const Vector3& a = checkObject<Vector3>(L, 1);
    const Vector3& b = checkObject<Vector3>(L, 2);
    pushCopy(L, Vector3{a.x * b.x, a.y * b.y, a.z * b.z});
    return 1;
}

int vectorDivide(lua_State* L)
{
    const Vector3& a = checkObject<Vector3>(L, 1);
    const Vector3& b = checkObject<Vector3>(L, 2);
    pushCopy(L, Vector3{a.x / b.x, a.y / b.y, a.z / b.z});
    return 1;
}

int vectorToString(lua_State* L)
{
    const Vector3& self = checkObject<Vector3>(L, 1);
    char text[96];
    std::snprintf(text, sizeof text, "(%.3f, %.3f, %.3f)", static_cast<double>(self.x), static_cast<double>(self.y), static_cast<double>(self.z));
    lua_pushstring(L, text);
    return 1;
}

int concatenate(lua_State* L)
{
    lua_settop(L, 2);
    lua_getglobal(L, "tostring");
    lua_pushvalue(L, 1);
    lua_call(L, 1, 1);
    lua_getglobal(L, "tostring");
    lua_pushvalue(L, 2);
    lua_call(L, 1, 1);
    lua_concat(L, 2);
    return 1;
}

int quaternionMultiply(lua_State* L)
{
    const Quaternion& q = checkObject<Quaternion>(L, 1);
    pushCopy(L, rotateByInverse({-q.x, -q.y, -q.z, q.w}, checkObject<Vector3>(L, 2)));
    return 1;
}

int quaternionNormalize(lua_State* L)
{
    Quaternion& q = checkObject<Quaternion>(L, 1);
    const float scale = 1.0f / std::sqrt(q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w);
    q = {q.x * scale, q.y * scale, q.z * scale, q.w * scale};
    return 0;
}

int quaternionInverse(lua_State* L)
{
    const Quaternion& q = checkObject<Quaternion>(L, 1);
    const float scale = 1.0f / (q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w);
    pushCopy(L, Quaternion{-q.x * scale, -q.y * scale, -q.z * scale, q.w * scale});
    return 1;
}

int quaternionToString(lua_State* L)
{
    const Quaternion& q = checkObject<Quaternion>(L, 1);
    char text[128];
    std::snprintf(text, sizeof text, "(%.3f, %.3f, %.3f, %.3f)", static_cast<double>(q.w), static_cast<double>(q.x), static_cast<double>(q.y), static_cast<double>(q.z));
    lua_pushstring(L, text);
    return 1;
}

}

void registerMath(lua_State* L)
{
    ClassBuilder<Vector3>(L, "float3")
        .constructor(newVector)
        .field<&Vector3::x>("x")
        .field<&Vector3::y>("y")
        .field<&Vector3::z>("z")
        .method("length", vectorLength)
        .method("scale", vectorScale)
        .method("scaleCopy", vectorScaleCopy)
        .method("normalize", vectorNormalize)
        .method("cross", vectorCross)
        .method("toRadians", vectorToRadians)
        .method("distance", vectorDistance)
        .method("getPerpendicularVector", vectorPerpendicular)
        .metamethod("__add", vectorAdd)
        .metamethod("__sub", vectorSubtract)
        .metamethod("__unm", vectorNegate)
        .metamethod("__mul", vectorMultiply)
        .metamethod("__div", vectorDivide)
        .metamethod("__concat", concatenate)
        .metamethod("__tostring", vectorToString);
    lua_getglobal(L, "float3");
    lua_setglobal(L, "Vector3");

    ClassBuilder<Quaternion>(L, "Quaternion")
        .constructor(newQuaternion)
        .field<&Quaternion::x>("x")
        .field<&Quaternion::y>("y")
        .field<&Quaternion::z>("z")
        .field<&Quaternion::w>("w")
        .method("multiply", quaternionMultiply)
        .method("normalize", quaternionNormalize)
        .method("inverse", quaternionInverse)
        .metamethod("__tostring", quaternionToString);

    ClassBuilder<Color>(L, "color")
        .constructor(newColor)
        .field<&Color::r>("r")
        .field<&Color::g>("g")
        .field<&Color::b>("b")
        .field<&Color::a>("a");
}

}
