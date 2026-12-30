#include "resources/collada_library.h"

#include "platform/file_system.h"
#include "resources/collada.h"

#include <algorithm>
#include <cctype>

namespace beamng {

namespace {

bool isCollada(std::string name)
{
    std::transform(name.begin(), name.end(), name.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return name.size() > 4 && name.compare(name.size() - 4, 4, ".dae") == 0;
}

}

void ColladaLibrary::loadDirectory(const std::string& directory)
{
    std::vector<std::string> names = files::listDirectory(directory);
    std::sort(names.begin(), names.end());
    for (const std::string& name : names) {
        if (isCollada(name))
            loadFile(directory + name);
    }
}

void ColladaLibrary::loadFile(const std::string& path)
{
    for (MeshData& mesh : loadCollada(path)) {
        const std::string name = mesh.name;
        meshes_.emplace(name, std::make_shared<const MeshData>(std::move(mesh)));
    }
}

std::shared_ptr<const MeshData> ColladaLibrary::findMesh(const std::string& name)
{
    const auto found = meshes_.find(name);
    return found == meshes_.end() ? nullptr : found->second;
}

std::vector<std::string> ColladaLibrary::meshNames()
{
    std::vector<std::string> names;
    for (const auto& [name, mesh] : meshes_)
        names.push_back(name);
    return names;
}

}
