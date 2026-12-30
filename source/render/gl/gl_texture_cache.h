#pragma once

#include "render/gl/gl_objects.h"

#include <array>
#include <map>
#include <string>

namespace beamng::gl {

class TextureCache {
public:
    TextureCache();

    void clear();
    void setReduction(int levels) { reduction_ = levels; }
    const TexturePointer& color(const std::string& path);
    const TexturePointer& normalMap(const std::string& path);
    const TexturePointer& cube(const std::array<std::string, 6>& faces);
    const TexturePointer& white() const { return white_; }
    const TexturePointer& flatNormal() const { return flatNormal_; }

private:
    TexturePointer load(const std::string& path) const;
    TexturePointer loadCube(const std::array<std::string, 6>& faces) const;

    int reduction_ = 0;
    TexturePointer white_;
    TexturePointer flatNormal_;
    TexturePointer emptyCube_;
    std::map<std::string, TexturePointer> textures_;
    std::map<std::string, TexturePointer> normalMaps_;
    std::map<std::string, TexturePointer> cubes_;
};

}
