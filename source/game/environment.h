#pragma once

#include <map>
#include <string>

namespace beamng {

class BeamEngine;
class Level;

class Environment {
public:
    Environment() = default;
    explicit Environment(const Level& level);

    bool set(const std::string& name, float value);
    void apply(Level& level, BeamEngine& engine) const;
    std::string describe() const;

private:
    std::map<std::string, float> values_;
    float calmCloudSpeed_ = 1.0f;
};

}
