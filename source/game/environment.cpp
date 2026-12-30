#include "game/environment.h"

#include "engine/beam_engine.h"
#include "world/level.h"

#include <cmath>
#include <cstdio>

namespace beamng {

namespace {

constexpr float kSunriseHour = 6.0f;
constexpr float kDegreesPerHour = 15.0f;
constexpr float kCloudSpeedPerWind = 0.2f;

}

Environment::Environment(const Level& level) : calmCloudSpeed_(level.clouds.windSpeed)
{
    values_ = {{"time", kSunriseHour + level.sky.elevation / kDegreesPerHour}, {"clouds", level.clouds.coverage}, {"fog", level.fogDensity},
               {"wind", 0.0f}, {"gravity", SimulationSettings{}.gravity}};
}

bool Environment::set(const std::string& name, float value)
{
    const auto found = values_.find(name);
    if (found == values_.end() || !std::isfinite(value))
        return false;
    found->second = value;
    return true;
}

void Environment::apply(Level& level, BeamEngine& engine) const
{
    const float wind = values_.at("wind");
    level.sky.elevation = (values_.at("time") - kSunriseHour) * kDegreesPerHour;
    level.clouds.coverage = values_.at("clouds");
    level.clouds.windSpeed = calmCloudSpeed_ * (1.0f + wind * kCloudSpeedPerWind);
    level.fogDensity = values_.at("fog");
    engine.setGravity(values_.at("gravity"));
    engine.setWind({wind, 0.0f, 0.0f});
}

std::string Environment::describe() const
{
    std::string result = "{";
    for (const auto& [name, value] : values_) {
        char text[64];
        std::snprintf(text, sizeof text, "%s\"%s\":%g", result.size() > 1 ? "," : "", name.c_str(), static_cast<double>(value));
        result += text;
    }
    return result + "}";
}

}
