#pragma once

#include "vehicle/mesh_data.h"

#include <map>

namespace beamng {

class ColladaLibrary final : public MeshLibrary {
public:
    void loadDirectory(const std::string& directory);
    void loadFile(const std::string& path);

    std::shared_ptr<const MeshData> findMesh(const std::string& name) override;
    std::vector<std::string> meshNames() override;

private:
    std::map<std::string, std::shared_ptr<const MeshData>> meshes_;
};

}
