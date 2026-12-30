#pragma once

#include <functional>
#include <string>
#include <vector>

namespace beamng {

struct VideoMode {
    int width = 0;
    int height = 0;
    int refreshRate = 60;
    bool fullscreen = false;
    bool verticalSync = true;
    std::string display;
};

class GameWindow {
public:
    virtual ~GameWindow() = default;
    virtual void showPage(const std::string& path) = 0;
    virtual void runJavaScript(const std::string& code) = 0;
    virtual void confirm(const std::string& title, const std::string& question, std::function<void()> accepted) = 0;
    virtual std::vector<std::string> displays() const = 0;
    virtual std::vector<VideoMode> videoModes(const std::string& display) const = 0;
    virtual VideoMode videoMode() const = 0;
    virtual void setVideoMode(const VideoMode& mode) = 0;
    virtual int videoMemory() const = 0;
    virtual void quit() = 0;
};

}
