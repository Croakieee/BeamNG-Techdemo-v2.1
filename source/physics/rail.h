#pragma once

#include <vector>

namespace beamng {

constexpr int kNoRail = -1;
constexpr int kNoRailLink = -1;

struct RailLink {
    int node = 0;
    bool capped = false;
    bool broken = false;
};

struct Rail {
    std::vector<RailLink> links;
    bool looped = false;

    int segmentCount() const { return static_cast<int>(links.size()) - 1; }
};

struct Slidenode {
    int link = kNoRailLink;
    int node = 0;
    int rail = kNoRail;
    float spring = 0.0f;
    float tolerance = 0.0f;
    float strength = 0.0f;
    float capSpring = 0.0f;
    float capStrength = 0.0f;
};

struct SlidenodeDescription {
    int node = 0;
    int rail = kNoRail;
    bool attached = true;
    bool snapToRail = false;
    float tolerance = 0.0f;
    float spring = 0.0f;
    float strength = 0.0f;
    float capStrength = 0.0f;
};

}
