#include "physics/terrain.h"

#include <cmath>
#include <utility>

namespace beamng {

void Terrain::load(TerrainDescription description)
{
    data_ = std::move(description);
    inverseSquareSize_ = 1.0f / data_.squareSize;
}

Terrain::Cell Terrain::locate(const Vector3& position) const
{
    float column = 0.0f;
    float row = 0.0f;
    Cell cell;
    cell.fractionX = std::modf((position.x - data_.origin.x) * inverseSquareSize_, &column);
    cell.fractionY = std::modf((position.y - data_.origin.y) * inverseSquareSize_, &row);
    if (column >= 0.0f && row >= 0.0f && column < static_cast<float>(data_.width) && row < static_cast<float>(data_.height))
        cell.index = static_cast<int>(column) + static_cast<int>(row) * data_.stride;
    return cell;
}

float Terrain::heightAt(const Vector3& position) const
{
    const Cell cell = locate(position);
    if (cell.index < 0)
        return 0.0f;

    const bool lowerTriangle = cell.fractionX > cell.fractionY;
    const int columnBase = cell.index + (lowerTriangle ? 1 : 0);
    const int rowBase = cell.index + (lowerTriangle ? 0 : data_.stride);
    const float slopeY = static_cast<float>(sample(columnBase + data_.stride) - sample(columnBase));
    const float slopeX = static_cast<float>(sample(rowBase + 1) - sample(rowBase));
    const float level = slopeY * cell.fractionY + (slopeX * cell.fractionX + static_cast<float>(sample(cell.index)));
    return level * data_.heightScale + data_.origin.z;
}

Vector3 Terrain::normalAt(const Vector3& position) const
{
    const Cell cell = locate(position);
    if (cell.index < 0)
        return {0.0f, 0.0f, 1.0f};

    const bool lowerTriangle = cell.fractionX > cell.fractionY;
    const int columnBase = cell.index + (lowerTriangle ? 1 : 0);
    const int rowBase = cell.index + (lowerTriangle ? 0 : data_.stride);
    const float slopeScale = data_.heightScale * data_.squareSize;
    const Vector3 normal{static_cast<float>(sample(rowBase) - sample(rowBase + 1)) * slopeScale,
                         static_cast<float>(sample(columnBase) - sample(columnBase + data_.stride)) * slopeScale,
                         data_.squareSize * data_.squareSize};
    return normal * (1.0f / std::sqrt((normal.y * normal.y + normal.x * normal.x) + normal.z * normal.z));
}

SurfaceMaterial Terrain::materialAt(const Vector3& position) const
{
    const Cell cell = locate(position);
    return cell.index < 0 ? SurfaceMaterial{} : data_.materials[static_cast<std::size_t>(cell.index)];
}

}
