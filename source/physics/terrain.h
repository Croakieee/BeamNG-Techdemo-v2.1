#pragma once

#include "physics/vector3.h"

#include <cstdint>
#include <vector>

namespace beamng {

struct SurfaceMaterial {
    int groundModel = 0;
    float layerDepth = 0.0f;
};

struct TerrainDescription {
    int width = 0;
    int height = 0;
    int stride = 0;
    float squareSize = 1.0f;
    float heightScale = 1.0f;
    Vector3 origin;
    std::vector<std::uint16_t> heights;
    std::vector<SurfaceMaterial> materials;
};

class Terrain {
public:
    void load(TerrainDescription description);

    float heightAt(const Vector3& position) const;
    Vector3 normalAt(const Vector3& position) const;
    SurfaceMaterial materialAt(const Vector3& position) const;

private:
    struct Cell {
        int index = -1;
        float fractionX = 0.0f;
        float fractionY = 0.0f;
    };

    Cell locate(const Vector3& position) const;
    int sample(int index) const { return data_.heights[static_cast<std::size_t>(index)]; }

    TerrainDescription data_;
    float inverseSquareSize_ = 1.0f;
};

}
