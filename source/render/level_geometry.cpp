#include "render/level_geometry.h"

#include "render/view_math.h"

#include <algorithm>
#include <cmath>
#include <random>

namespace beamng {

namespace {

constexpr int kTerrainChunk = 64;
constexpr int kGrassPerCell = 40;

}

TerrainGeometry terrainGeometry(const TerrainSurface& terrain)
{
    TerrainGeometry result;
    std::vector<std::uint16_t>& cells = result.cells;
    std::vector<std::uint32_t>& indices = result.indices;
    for (int y = 0; y < terrain.size; y += kTerrainChunk) {
        for (int x = 0; x < terrain.size; x += kTerrainChunk) {
            float low = terrain.height(x, y);
            float high = low;
            for (int row = 0; row <= kTerrainChunk; ++row) {
                for (int column = 0; column <= kTerrainChunk; ++column) {
                    low = std::fmin(low, terrain.height(x + column, y + row));
                    high = std::fmax(high, terrain.height(x + column, y + row));
                }
            }
            const int step = high - low < 0.001f ? kTerrainChunk : 1;
            const int count = kTerrainChunk / step;
            TerrainChunk chunk;
            chunk.firstIndex = indices.size();
            const auto firstVertex = static_cast<std::uint32_t>(cells.size() / 2);
            for (int row = 0; row <= count; ++row) {
                for (int column = 0; column <= count; ++column) {
                    cells.push_back(static_cast<std::uint16_t>(x + column * step));
                    cells.push_back(static_cast<std::uint16_t>(y + row * step));
                }
            }
            for (int row = 0; row < count; ++row) {
                for (int column = 0; column < count; ++column) {
                    const std::uint32_t corner = firstVertex + static_cast<std::uint32_t>(row * (count + 1) + column);
                    const std::uint32_t above = corner + static_cast<std::uint32_t>(count) + 1;
                    indices.insert(indices.end(), {corner, corner + 1, above + 1, corner, above + 1, above});
                }
            }
            chunk.indexCount = indices.size() - chunk.firstIndex;
            const float half = static_cast<float>(kTerrainChunk) * terrain.squareSize * 0.5f;
            chunk.center = {terrain.origin.x + static_cast<float>(x) * terrain.squareSize + half,
                            terrain.origin.y + static_cast<float>(y) * terrain.squareSize + half, (low + high) * 0.5f};
            chunk.radius = std::sqrt(half * half * 2.0f + (high - low) * (high - low) * 0.25f);
            result.chunks.push_back(chunk);
        }
    }
    result.uniforms.originAndSquare = toSimd4(terrain.origin, terrain.squareSize);
    result.uniforms.size = terrain.size;
    result.uniforms.layerCount = std::min(static_cast<int>(terrain.layers.size()), BEAMNG_TERRAIN_LAYERS);
    for (int i = 0; i < result.uniforms.layerCount; ++i) {
        const TerrainLayer& layer = terrain.layers[static_cast<std::size_t>(i)];
        result.uniforms.layers[i].sizes = simd_make_float4(layer.diffuseSize, layer.detailSize, layer.detailDistance, layer.macroSize);
        result.uniforms.layers[i].strengths = simd_make_float4(layer.detailStrength, layer.detailMap.empty() ? 0.0f : 1.0f,
                                                               layer.normalMap.empty() ? 0.0f : 1.0f, layer.macroStrength);
    }
    return result;
}

std::vector<Vertex> roadVertices(const Road& road)
{
    std::vector<Vertex> vertices;
    for (const RoadVertex& source : road.vertices) {
        Vertex vertex;
        vertex.position = source.position;
        vertex.normal = {0.0f, 0.0f, 1.0f};
        vertex.tangent = {1.0f, 0.0f, 0.0f};
        vertex.u = source.u;
        vertex.v = source.v;
        vertices.push_back(vertex);
    }
    return vertices;
}

std::vector<GrassUniforms> grassBlades(const Level& level)
{
    std::vector<GrassUniforms> blades;
    std::minstd_rand generator(1);
    std::uniform_real_distribution<float> unit(0.0f, 1.0f);
    const TerrainSurface& terrain = level.terrain;
    if (!level.grass.empty()) {
        const GrassDescription& cover = level.grass.front();
        for (int y = 0; y < terrain.size; ++y) {
            for (int x = 0; x < terrain.size; ++x) {
                const std::uint8_t id = terrain.layerIndices[static_cast<std::size_t>(y * terrain.size + x)];
                if (id >= terrain.layers.size() || !torque::sameText(terrain.layers[id].name, cover.layer))
                    continue;
                for (int i = 0; i < kGrassPerCell; ++i) {
                    const float px = terrain.origin.x + (static_cast<float>(x) + unit(generator)) * terrain.squareSize;
                    const float py = terrain.origin.y + (static_cast<float>(y) + unit(generator)) * terrain.squareSize;
                    const float size = cover.minimumSize + (cover.maximumSize - cover.minimumSize) * unit(generator);
                    blades.push_back({simd_make_float4(px, py, terrain.heightAt(px, py), size)});
                }
            }
        }
    }
    std::shuffle(blades.begin(), blades.end(), generator);
    return blades;
}

}
