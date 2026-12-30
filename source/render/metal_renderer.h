#pragma once

#include "render/overlay_picture.h"

#import <MetalKit/MetalKit.h>

#include <memory>
#include <string>
#include <vector>

namespace beamng {

class Game;

struct FrameRequest {
    double showAt = 0.0;
    double scale = 1.0;
    std::vector<OverlayPicture> pictures;
};

class MetalRenderer {
public:
    MetalRenderer(MTKView* view, const std::string& shaderDirectory);
    ~MetalRenderer();

    void draw(Game& game, MTKView* view, const FrameRequest& request);
    double drawingTime() const;
    double waitingTime() const;

private:
    struct Implementation;
    std::unique_ptr<Implementation> implementation_;
};

}
