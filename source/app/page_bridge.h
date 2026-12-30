#pragma once

#include <string>

namespace beamng {

std::string bridgeScript(const std::string& transport, const std::string& build);
std::string overlayWatchScript(const std::string& transport);
std::string mimeType(const std::string& path);

}
