#include "scripting/bindings.h"

#include "platform/sockets.h"

#include <chrono>
#include <thread>
#include <vector>

namespace beamng::script {

namespace {

constexpr int kDatagramSize = 8192;

struct UdpSocket {
    sockets::Handle handle = sockets::kNone;
    int timeout = -1;
};

int fail(lua_State* L, const char* reason)
{
    lua_pushnil(L);
    lua_pushstring(L, reason);
    return 2;
}

bool resolve(const char* host, const char* port, sockaddr_in& address)
{
    sockets::start();
    if (std::string(host) == "*")
        host = "0.0.0.0";
    addrinfo hints{};
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_DGRAM;
    addrinfo* found = nullptr;
    if (getaddrinfo(host, port, &hints, &found) != 0 || !found)
        return false;
    address = *reinterpret_cast<const sockaddr_in*>(found->ai_addr);
    freeaddrinfo(found);
    return true;
}

int finish(lua_State* L, std::ptrdiff_t result)
{
    if (result < 0)
        return fail(L, sockets::wouldBlock() ? "timeout" : "socket error");
    lua_pushinteger(L, static_cast<lua_Integer>(result));
    return 1;
}

int newUdp(lua_State* L)
{
    sockets::start();
    const sockets::Handle handle = ::socket(AF_INET, SOCK_DGRAM, 0);
    if (handle == sockets::kNone)
        return fail(L, "unable to create socket");
    pushPointer(L, new UdpSocket{handle, -1});
    return 1;
}

int closeUdp(lua_State* L)
{
    UdpSocket* socket = toObject<UdpSocket>(L, 1);
    if (socket && socket->handle != sockets::kNone) {
        sockets::close(socket->handle);
        socket->handle = sockets::kNone;
    }
    return 0;
}

int collectUdp(lua_State* L)
{
    closeUdp(L);
    delete toObject<UdpSocket>(L, 1);
    return 0;
}

int sendTo(lua_State* L)
{
    std::size_t size = 0;
    const char* data = luaL_checklstring(L, 2, &size);
    sockaddr_in address{};
    if (!resolve(luaL_checkstring(L, 3), luaL_checkstring(L, 4), address))
        return fail(L, "host not found");
    return finish(L, ::sendto(checkObject<UdpSocket>(L, 1).handle, data, static_cast<sockets::Size>(size), 0, reinterpret_cast<const sockaddr*>(&address), sizeof address));
}

int send(lua_State* L)
{
    std::size_t size = 0;
    const char* data = luaL_checklstring(L, 2, &size);
    return finish(L, ::send(checkObject<UdpSocket>(L, 1).handle, data, static_cast<sockets::Size>(size), 0));
}

int setSocketName(lua_State* L)
{
    sockaddr_in address{};
    if (!resolve(luaL_checkstring(L, 2), luaL_checkstring(L, 3), address))
        return fail(L, "host not found");
    return finish(L, ::bind(checkObject<UdpSocket>(L, 1).handle, reinterpret_cast<const sockaddr*>(&address), sizeof address) == 0 ? 1 : -1);
}

int setPeerName(lua_State* L)
{
    sockaddr_in address{};
    if (!resolve(luaL_checkstring(L, 2), luaL_checkstring(L, 3), address))
        return fail(L, "host not found");
    return finish(L, ::connect(checkObject<UdpSocket>(L, 1).handle, reinterpret_cast<const sockaddr*>(&address), sizeof address) == 0 ? 1 : -1);
}

int setTimeout(lua_State* L)
{
    checkObject<UdpSocket>(L, 1).timeout = lua_isnoneornil(L, 2) ? -1 : static_cast<int>(luaL_checknumber(L, 2) * 1000.0);
    lua_pushinteger(L, 1);
    return 1;
}

int receiveData(lua_State* L, bool withSender)
{
    const UdpSocket& socket = checkObject<UdpSocket>(L, 1);
    if (!sockets::waitForData(socket.handle, socket.timeout))
        return fail(L, "timeout");
    std::vector<char> buffer(static_cast<std::size_t>(luaL_optint(L, 2, kDatagramSize)));
    sockaddr_in address{};
    socklen_t addressSize = sizeof address;
    const std::ptrdiff_t size = ::recvfrom(socket.handle, buffer.data(), static_cast<sockets::Size>(buffer.size()), 0, reinterpret_cast<sockaddr*>(&address), &addressSize);
    if (size < 0)
        return fail(L, "socket error");
    lua_pushlstring(L, buffer.data(), static_cast<std::size_t>(size));
    if (!withSender)
        return 1;
    char host[INET_ADDRSTRLEN] = {};
    inet_ntop(AF_INET, &address.sin_addr, host, sizeof host);
    lua_pushstring(L, host);
    lua_pushinteger(L, ntohs(address.sin_port));
    return 3;
}

int receive(lua_State* L)
{
    return receiveData(L, false);
}

int receiveFrom(lua_State* L)
{
    return receiveData(L, true);
}

int currentTime(lua_State* L)
{
    lua_pushnumber(L, std::chrono::duration<double>(std::chrono::system_clock::now().time_since_epoch()).count());
    return 1;
}

int sleep(lua_State* L)
{
    std::this_thread::sleep_for(std::chrono::duration<double>(luaL_checknumber(L, 1)));
    return 0;
}

int skip(lua_State* L)
{
    const int amount = luaL_checkint(L, 1);
    const int remaining = lua_gettop(L) - amount - 1;
    return remaining > 0 ? remaining : 0;
}

constexpr const char* kProtection = R"(
local socket = ...
function socket.newtry(finalizer)
    return function(first, ...)
        if not first then
            if finalizer then pcall(finalizer) end
            error({(...)}, 0)
        end
        return first, ...
    end
end
socket.try = socket.newtry()
function socket.protect(f)
    local function finish(ok, first, ...)
        if ok then return first, ... end
        if type(first) == 'table' then return nil, first[1] end
        error(first, 0)
    end
    return function(...) return finish(pcall(f, ...)) end
end
)";

int openSocketModule(lua_State* L)
{
    lua_newtable(L);
    const luaL_Reg functions[] = {{"udp", newUdp}, {"gettime", currentTime}, {"sleep", sleep}, {"skip", skip}, {nullptr, nullptr}};
    luaL_register(L, nullptr, functions);
    lua_pushstring(L, "UDP 1.0");
    lua_setfield(L, -2, "_VERSION");
    lua_newtable(L);
    lua_setfield(L, -2, "dns");
    if (luaL_loadstring(L, kProtection) != 0)
        return lua_error(L);
    lua_pushvalue(L, -2);
    lua_call(L, 1, 0);
    return 1;
}

}

void registerSocket(lua_State* L)
{
    ClassBuilder<UdpSocket>(L, "UdpSocket")
        .method("sendto", sendTo)
        .method("send", send)
        .method("setsockname", setSocketName)
        .method("setpeername", setPeerName)
        .method("settimeout", setTimeout)
        .method("receive", receive)
        .method("receivefrom", receiveFrom)
        .method("close", closeUdp)
        .metamethod("__gc", collectUdp);
    lua_getglobal(L, "package");
    lua_getfield(L, -1, "preload");
    lua_pushcfunction(L, openSocketModule);
    lua_setfield(L, -2, "socket");
    lua_pop(L, 2);
}

}
