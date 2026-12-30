#pragma once

#include "audio/sdl_audio_output.h"
#include "desktop/controllers.h"
#include "desktop/desktop_window.h"
#include "game/game.h"
#include "render/gl/gl_renderer.h"

#include <SDL3/SDL_events.h>
#include <SDL3/SDL_video.h>

#include <memory>
#include <string>

namespace beamng {

class Application {
public:
    Application(SDL_Window* window, const std::string& shaderDirectory);

    void run();

private:
    void receiveMessage(const std::string& kind, const std::string& text);
    void handle(const SDL_Event& event);
    void handleKey(const SDL_KeyboardEvent& key);
    bool handleMouseLook(const SDL_Event& event);
    void drawFrame();

    SDL_Window* window_;
    GlRenderer renderer_;
    SdlAudioOutput audio_;
    DesktopWindow gameWindow_;
    Game game_;
    Controllers controllers_;
    double lastFrame_ = 0.0;
};

}
