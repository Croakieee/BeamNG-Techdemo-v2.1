#pragma once

#include "render/gl/gl_renderer.h"

#include <SDL3/SDL_events.h>
#include <SDL3/SDL_video.h>

#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace beamng {

class PageOverlay {
public:
    using MessageHandler = std::function<void(const std::string& kind, const std::string& text)>;

    static int runHelper(int argc, char** argv);
    static bool start(int argc, char** argv, const std::string& programDirectory, const std::string& cacheDirectory);
    static void stop();

    PageOverlay(SDL_Window* window, MessageHandler handler);
    ~PageOverlay();
    PageOverlay(const PageOverlay&) = delete;
    PageOverlay& operator=(const PageOverlay&) = delete;

    void load(const std::string& path);
    void run(const std::string& code);
    void update();
    void resized();
    void handle(const SDL_Event& event);
    OverlayImage image();
    bool editingText() const { return editingText_; }

private:
    class Client;

    void receive(const std::string& kind, const std::string& text);

    SDL_Window* window_;
    MessageHandler handler_;
    std::vector<std::string> pending_;
    bool editingText_ = false;
    std::shared_ptr<Client> client_;
};

}
