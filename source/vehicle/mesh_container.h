#pragma once

#include "vehicle/mesh_data.h"

#include <map>
#include <memory>
#include <string>
#include <vector>

namespace beamng {

class MeshContainer {
public:
    explicit MeshContainer(std::shared_ptr<MeshLibrary> library) : library_(std::move(library)) {}

    std::shared_ptr<const MeshData> findMesh(const std::string& name) { return library_->findMesh(name); }

    void setAlpha(float alpha, const std::string& mesh, bool affectsAll);
    float getAlpha(const std::string& mesh) const;
    int getSwitchableMaterial(const std::string& original, const std::string& initial, const std::string& mesh);
    std::string getMeshesContainingMaterial(const std::string& material);
    std::string getMeshsMaterials(const std::string& mesh);
    bool switchMaterial(int id, const std::string& material);
    void resetMaterials(int id);
    void destroyMaterials();

    const std::string& materialFor(const std::string& mesh, const std::string& original) const;

private:
    struct Switch {
        std::string mesh;
        std::string original;
        std::string initial;
        std::string current;
    };

    std::shared_ptr<MeshLibrary> library_;
    std::vector<Switch> switches_;
    std::map<std::string, float> alpha_;
    float defaultAlpha_ = 1.0f;
};

}
