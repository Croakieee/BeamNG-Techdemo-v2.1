#pragma once

#include <map>
#include <string>

namespace beamng {

class Game;

class Gamepad {
public:
    void update(Game& game);

private:
    void button(Game& game, const std::string& name, bool pressed);
    void axis(Game& game, const std::string& name, float value);

    std::map<std::string, float> state_;
};

}
