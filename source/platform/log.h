#pragma once

#include <string>

namespace beamng::log {

enum class Level {
    Debug = 0,
    Info = 1,
    Warning = 2,
    Error = 3,
    Always = 4,
};

void setLevel(Level level);
void write(Level level, const std::string& message, bool newLine = true);

inline void debug(const std::string& message) { write(Level::Debug, message); }
inline void info(const std::string& message) { write(Level::Info, message); }
inline void warning(const std::string& message) { write(Level::Warning, message); }
inline void error(const std::string& message) { write(Level::Error, message); }
inline void always(const std::string& message) { write(Level::Always, message); }

}
