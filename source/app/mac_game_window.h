#pragma once

#include "app/frame_pacer.h"
#include "app/web_overlay.h"
#include "game/game_window.h"

#import <MetalKit/MetalKit.h>

namespace beamng {

class MacGameWindow final : public GameWindow {
public:
    MacGameWindow(NSWindow* window, MTKView* view, WebOverlay::MessageHandler handler);

    void showPage(const std::string& path) override { overlay_.load(path); }
    void runJavaScript(const std::string& code) override { overlay_.run(code); }
    void confirm(const std::string& title, const std::string& question, std::function<void()> accepted) override;
    std::vector<std::string> displays() const override;
    std::vector<VideoMode> videoModes(const std::string& display) const override;
    VideoMode videoMode() const override;
    void setVideoMode(const VideoMode& mode) override;
    int videoMemory() const override;
    void quit() override { [NSApp terminate:nil]; }

    void flush(bool playing, double now) { overlay_.flush(playing, now); }
    void pointerUsed(double now) { overlay_.pointerUsed(now); }
    const std::vector<OverlayPicture>& pictures() const { return overlay_.pictures(); }
    void fullscreenChanged();
    bool editingText() const { return overlay_.editingText(); }
    FramePlan planFrame(double nextRefresh) { return pacer_.plan(nextRefresh); }
    bool holdFrame(double waitingTime) { return mode_.verticalSync && pacer_.holdFrame(waitingTime); }
    int framesPerSecond() const { return pacer_.framesPerSecond(); }
    double renderScale() const { return pacer_.renderScale(); }
    bool verticalSync() const { return mode_.verticalSync; }
    void balance(double drawingTime);

private:
    bool fullscreen() const { return (window_.styleMask & NSWindowStyleMaskFullScreen) != 0; }
    void moveToDisplay();
    void resizeWindow();
    void updateDrawable();

    NSWindow* window_;
    MTKView* view_;
    WebOverlay overlay_;
    VideoMode mode_;
    FramePacer pacer_;
    bool changingFullscreen_ = false;
};

}
