#include "desktop/application.h"

#include "desktop/key_names.h"

#include <SDL3/SDL_timer.h>

#include <cstdlib>
#include <utility>

namespace beamng {

namespace {

constexpr float kWheelStep = 0.005f;
constexpr Uint32 kHiddenDelay = 50;

double currentTime()
{
    return static_cast<double>(SDL_GetTicksNS()) * 1.0e-9;
}

}

Application::Application(SDL_Window* window, const std::string& shaderDirectory)
    : window_(window), renderer_(shaderDirectory),
      gameWindow_(window, [this](const std::string& kind, const std::string& text) { receiveMessage(kind, text); }), game_(gameWindow_, audio_)
{
    game_.start();
}

void Application::run()
{
    lastFrame_ = currentTime();
    while (!gameWindow_.closing()) {
        SDL_Event event;
        while (SDL_PollEvent(&event))
            handle(event);
        gameWindow_.overlay().update();
        if (gameWindow_.askPending())
            lastFrame_ = currentTime();
        drawFrame();
    }
    game_.saveSettings();
}

void Application::receiveMessage(const std::string& kind, const std::string& text)
{
    if (kind == "zoom")
        game_.handleZoom(static_cast<float>(std::atof(text.c_str())) * kWheelStep);
    else
        game_.handlePageMessage(kind, text);
}

void Application::handle(const SDL_Event& event)
{
    switch (event.type) {
    case SDL_EVENT_QUIT:
        gameWindow_.quit();
        return;
    case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
    case SDL_EVENT_WINDOW_DISPLAY_SCALE_CHANGED:
        gameWindow_.resized();
        return;
    case SDL_EVENT_WINDOW_MINIMIZED:
    case SDL_EVENT_WINDOW_OCCLUDED:
        audio_.setPaused(true);
        return;
    case SDL_EVENT_WINDOW_RESTORED:
    case SDL_EVENT_WINDOW_EXPOSED:
        audio_.setPaused(false);
        return;
    case SDL_EVENT_JOYSTICK_ADDED:
        controllers_.added(event.jdevice.which);
        return;
    case SDL_EVENT_JOYSTICK_REMOVED:
        controllers_.removed(event.jdevice.which);
        return;
    case SDL_EVENT_WINDOW_FOCUS_LOST:
        game_.releaseKeys();
        break;
    case SDL_EVENT_KEY_DOWN:
    case SDL_EVENT_KEY_UP:
        handleKey(event.key);
        break;
    default:
        break;
    }
    if (!handleMouseLook(event))
        gameWindow_.overlay().handle(event);
}

void Application::handleKey(const SDL_KeyboardEvent& key)
{
    const std::string name = keyName(key.scancode);
    if (name.empty() || key.repeat || (key.down && gameWindow_.overlay().editingText()))
        return;
    const bool modifier = key.scancode >= SDL_SCANCODE_LCTRL && key.scancode <= SDL_SCANCODE_RGUI;
    game_.handleKey(modifier ? std::string{} : modifierNames(key.mod), name, key.down);
}

bool Application::handleMouseLook(const SDL_Event& event)
{
    if (!game_.playing())
        return false;
    if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN || event.type == SDL_EVENT_MOUSE_BUTTON_UP)
        return event.button.button == SDL_BUTTON_RIGHT;
    if (event.type != SDL_EVENT_MOUSE_MOTION || (event.motion.state & SDL_BUTTON_RMASK) == 0)
        return false;
    game_.handleMouseLook(event.motion.xrel, event.motion.yrel);
    return true;
}

void Application::drawFrame()
{
    const double now = currentTime();
    const double measured = now - std::exchange(lastFrame_, now);
    const FramePlan plan = gameWindow_.planFrame(measured, now);
    controllers_.update(game_);
    game_.update(static_cast<float>(plan.duration));
    int width = 0;
    int height = 0;
    SDL_GetWindowSizeInPixels(window_, &width, &height);
    if ((SDL_GetWindowFlags(window_) & SDL_WINDOW_MINIMIZED) != 0 || width <= 0 || height <= 0) {
        SDL_Delay(kHiddenDelay);
        return;
    }
    renderer_.draw(game_, width, height, gameWindow_.renderScale(), gameWindow_.overlay().image());
    SDL_GL_SwapWindow(window_);
    gameWindow_.balance(renderer_.drawingTime());
}

}
