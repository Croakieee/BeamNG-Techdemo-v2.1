#include "platform/file_system.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <sstream>

namespace beamng::files {

namespace {

std::string userDirectory;

std::string userPath(const std::string& path)
{
    if (userDirectory.empty() || path.empty() || path[0] == '/' || std::filesystem::path(path).is_absolute())
        return {};
    return userDirectory + "/" + path;
}

void collectNames(const std::string& path, std::vector<std::string>& names)
{
    std::error_code error;
    for (const auto& entry : std::filesystem::directory_iterator(path, error))
        names.push_back(entry.path().filename().string());
}

bool isFile(const std::string& path)
{
    std::error_code error;
    return !path.empty() && std::filesystem::is_regular_file(path, error);
}

}

void setUserDirectory(const std::string& path)
{
    userDirectory = path;
}

std::string readablePath(const std::string& path)
{
    const std::string own = userPath(path);
    return isFile(own) ? own : path;
}

std::string writablePath(const std::string& path)
{
    const std::string own = userPath(path);
    const std::string target = own.empty() ? path : own;
    std::error_code error;
    if (const std::filesystem::path folder = std::filesystem::path(target).parent_path(); !folder.empty())
        std::filesystem::create_directories(folder, error);
    return target;
}

bool directoryExists(const std::string& path)
{
    std::error_code error;
    return std::filesystem::is_directory(path, error);
}

bool fileExists(const std::string& path)
{
    return isFile(userPath(path)) || isFile(path);
}

std::vector<std::string> listDirectory(const std::string& path)
{
    std::vector<std::string> names;
    collectNames(path, names);
    collectNames(userPath(path), names);
    std::sort(names.begin(), names.end());
    names.erase(std::unique(names.begin(), names.end()), names.end());
    return names;
}

std::optional<std::string> readFile(const std::string& path)
{
    std::ifstream stream(readablePath(path), std::ios::binary);
    if (!stream)
        return std::nullopt;
    std::ostringstream content;
    content << stream.rdbuf();
    return content.str();
}

bool writeFile(const std::string& path, const std::string& content)
{
    std::ofstream stream(writablePath(path), std::ios::binary);
    stream.write(content.data(), static_cast<std::streamsize>(content.size()));
    return static_cast<bool>(stream);
}

}
