#pragma once

#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <arpa/inet.h>
#include <netdb.h>
#include <netinet/in.h>
#include <sys/socket.h>
#endif

#include <cstddef>

namespace beamng::sockets {

#ifdef _WIN32
using Handle = SOCKET;
using Size = int;
constexpr Handle kNone = INVALID_SOCKET;
#else
using Handle = int;
using Size = std::size_t;
constexpr Handle kNone = -1;
#endif

void start();
void close(Handle handle);
bool wouldBlock();
bool waitForData(Handle handle, int milliseconds);

}
