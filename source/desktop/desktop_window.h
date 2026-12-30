#pragma once

#include "app/frame_pacer.h"
#include "desktop/page_overlay.h"
#include "game/game_window.h"

#include <SDL3/SDL_video.h>

#include <functional>

namespace beamng {

class DesktopWindow final : public GameWindow {
public:
    DesktopWindow(SDL_Window* window, PageOverlay::MessageHandler handler);

    void showPage(const std::string& path) override { overlay_.load(path); }
    void runJavaScript(const std::string& code) override { overlay_.run(code); }
    void confirm(const std::string& title, const std::string& question, std::function<void()> accepted) override;
    std::vector<std::string> displays() const override;
    std::vector<VideoMode> videoModes(const std::string& display) const override;
    VideoMode videoMode() const override;
    void setVideoMode(const VideoMode& mode) override;
    int videoMemory() const override;
    void quit() override { closing_ = true; }

    PageOverlay& overlay() { return overlay_; }
    bool closing() const { return closing_; }
    bool askPending();
    void resized();
    FramePlan planFrame(double measured, double now);
    void balance(double drawingTime);
    double renderScale() const { return mode_.verticalSync ? pacer_.renderScale() : 1.0; }

private:
    SDL_DisplayID displayNamed(const std::string& name) const;
    bool fullscreen() const { return (SDL_GetWindowFlags(window_) & SDL_WINDOW_FULLSCREEN) != 0; }
    void enterFullscreen(SDL_DisplayID display);
    void leaveFullscreen(SDL_DisplayID display, bool resized);
    void applySwapInterval();

    SDL_Window* window_;
    PageOverlay overlay_;
    VideoMode mode_;
    FramePacer pacer_;
    std::function<void()> pendingQuestion_;
    int swapInterval_ = 0;
    bool closing_ = false;
};

}
