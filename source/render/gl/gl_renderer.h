#pragma once

#include <memory>
#include <string>

namespace beamng {

class Game;

struct OverlayImage {
    const void* pixels = nullptr;
    int width = 0;
    int height = 0;
    bool changed = false;
};

class GlRenderer {
public:
    explicit GlRenderer(const std::string& shaderDirectory);
    ~GlRenderer();
    GlRenderer(const GlRenderer&) = delete;
    GlRenderer& operator=(const GlRenderer&) = delete;

    void draw(Game& game, int width, int height, double scale, const OverlayImage& overlay);
    double drawingTime() const;

private:
    struct Implementation;
    std::unique_ptr<Implementation> implementation_;
};

}
