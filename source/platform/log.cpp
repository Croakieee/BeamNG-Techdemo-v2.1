#include "platform/log.h"

#include <cstdio>

namespace beamng::log {

namespace {

Level minimumLevel = Level::Warning;

const char* prefix(Level level)
{
    switch (level) {
    case Level::Debug: return "[debug] ";
    case Level::Info: return "[info] ";
    case Level::Warning: return "[warning] ";
    case Level::Error: return "[error] ";
    case Level::Always: return "";
    }
    return "";
}

}

void setLevel(Level level)
{
    minimumLevel = level;
}

void write(Level level, const std::string& message, bool newLine)
{
    if (level < minimumLevel)
        return;
    std::fputs(prefix(level), stdout);
    std::fwrite(message.data(), 1, message.size(), stdout);
    if (newLine)
        std::fputc('\n', stdout);
    std::fflush(stdout);
}

}
