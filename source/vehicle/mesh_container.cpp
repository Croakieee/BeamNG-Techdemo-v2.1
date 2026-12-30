#include "vehicle/mesh_container.h"

#include <set>

namespace beamng {

namespace {

constexpr int kNoMesh = -1;

}

void MeshContainer::setAlpha(float alpha, const std::string& mesh, bool)
{
    if (mesh.empty()) {
        defaultAlpha_ = alpha;
        alpha_.clear();
        return;
    }
    alpha_[mesh] = alpha;
}

float MeshContainer::getAlpha(const std::string& mesh) const
{
    const auto found = alpha_.find(mesh);
    return found == alpha_.end() ? defaultAlpha_ : found->second;
}

int MeshContainer::getSwitchableMaterial(const std::string& original, const std::string& initial, const std::string& mesh)
{
    if (!library_->findMesh(mesh))
        return kNoMesh;
    const std::string& start = initial.empty() ? original : initial;
    switches_.push_back({mesh, original, start, start});
    return static_cast<int>(switches_.size()) - 1;
}

std::string MeshContainer::getMeshesContainingMaterial(const std::string& material)
{
    std::set<std::string> names;
    for (const std::string& name : library_->meshNames()) {
        for (const MeshSection& section : library_->findMesh(name)->sections) {
            if (section.material == material)
                names.insert(name);
        }
    }
    std::string result;
    for (const std::string& name : names)
        result += name + " ";
    return result;
}

std::string MeshContainer::getMeshsMaterials(const std::string& mesh)
{
    std::set<std::string> names;
    if (const auto data = library_->findMesh(mesh)) {
        for (const MeshSection& section : data->sections)
            names.insert(section.material);
    }
    std::string result;
    for (const std::string& name : names)
        result += name + " ";
    return result;
}

bool MeshContainer::switchMaterial(int id, const std::string& material)
{
    if (id < 0 || id >= static_cast<int>(switches_.size()))
        return false;
    switches_[static_cast<std::size_t>(id)].current = material;
    return true;
}

void MeshContainer::resetMaterials(int id)
{
    if (id >= 0 && id < static_cast<int>(switches_.size()))
        switches_[static_cast<std::size_t>(id)].current = switches_[static_cast<std::size_t>(id)].initial;
}

void MeshContainer::destroyMaterials()
{
    switches_.clear();
}

const std::string& MeshContainer::materialFor(const std::string& mesh, const std::string& original) const
{
    for (const Switch& entry : switches_) {
        if (entry.original == original && entry.mesh == mesh)
            return entry.current;
    }
    return original;
}

}
