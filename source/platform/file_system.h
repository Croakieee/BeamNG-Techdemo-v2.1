#pragma once

#include <optional>
#include <string>
#include <vector>

namespace beamng::files {

void setUserDirectory(const std::string& path);
std::string readablePath(const std::string& path);
std::string writablePath(const std::string& path);
bool directoryExists(const std::string& path);
bool fileExists(const std::string& path);
std::vector<std::string> listDirectory(const std::string& path);
std::optional<std::string> readFile(const std::string& path);
bool writeFile(const std::string& path, const std::string& content);

}
