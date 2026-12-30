#pragma once

#include "render/shader_types.h"

#include <map>
#include <string>
#include <utility>
#include <vector>

namespace beamng {

class Game;
class Vehicle;

using SpriteBatches = std::map<std::pair<bool, std::string>, std::vector<SpriteUniforms>>;

std::vector<ColoredVertex> markVertices(const Game& game);
SpriteBatches spriteBatches(const Game& game, const FrameUniforms& uniforms);
std::vector<ColoredVertex> debugVertices(Vehicle& vehicle);

}
