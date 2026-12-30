#include "platform/sockets.h"

#ifndef _WIN32
#include <cerrno>
#include <poll.h>
#include <unistd.h>
#endif

namespace beamng::sockets {

#ifdef _WIN32

void start()
{
    static const int result = [] {
        WSADATA data{};
        return WSAStartup(MAKEWORD(2, 2), &data);
    }();
    static_cast<void>(result);
}

void close(Handle handle)
{
    closesocket(handle);
}

bool wouldBlock()
{
    return WSAGetLastError() == WSAEWOULDBLOCK;
}

bool waitForData(Handle handle, int milliseconds)
{
    WSAPOLLFD waiting{handle, POLLIN, 0};
    return WSAPoll(&waiting, 1, milliseconds) > 0;
}

#else

void start()
{
}

void close(Handle handle)
{
    ::close(handle);
}

bool wouldBlock()
{
    return errno == EAGAIN;
}

bool waitForData(Handle handle, int milliseconds)
{
    pollfd waiting{handle, POLLIN, 0};
    return ::poll(&waiting, 1, milliseconds) > 0;
}

#endif

}
