#pragma once

#include "vehicle/mesh_data.h"

#include <string>
#include <vector>

namespace beamng {

std::vector<MeshData> loadCollada(const std::string& path);

void computeTangents(MeshData& mesh);

}
