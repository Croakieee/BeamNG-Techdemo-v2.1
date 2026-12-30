#pragma once

#include "render/shader_types.h"
#include "world/level.h"

#include <cstdint>
#include <vector>

namespace beamng {

struct TerrainChunk {
    Vector3 center;
    float radius = 0.0f;
    std::size_t firstIndex = 0;
    std::size_t indexCount = 0;
};

struct TerrainGeometry {
    TerrainUniforms uniforms{};
    std::vector<std::uint16_t> cells;
    std::vector<std::uint32_t> indices;
    std::vector<TerrainChunk> chunks;
};

TerrainGeometry terrainGeometry(const TerrainSurface& terrain);
std::vector<Vertex> roadVertices(const Road& road);
std::vector<GrassUniforms> grassBlades(const Level& level);

}
