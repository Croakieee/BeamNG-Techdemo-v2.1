#pragma once

#include "app/overlay_mirror.h"

#import <WebKit/WebKit.h>

#include <functional>
#include <memory>
#include <string>
#include <vector>

@class WebOverlayDelegate;

namespace beamng {

class WebOverlay {
public:
    using MessageHandler = std::function<void(const std::string& kind, const std::string& text)>;

    WebOverlay(NSRect frame, id<MTLDevice> device, MessageHandler handler);

    WKWebView* view() const { return view_; }
    void load(const std::string& path);
    void run(const std::string& code);
    void flush(bool playing, double now);
    void pointerUsed(double now) { mirror_->pointerUsed(now); }
    const std::vector<OverlayPicture>& pictures() const { return mirror_->pictures(); }
    bool editingText() const { return editingText_; }

    void pageLoaded();
    void receive(const std::string& kind, const std::string& text);

private:
    WKWebView* view_;
    WebOverlayDelegate* delegate_;
    MessageHandler handler_;
    std::unique_ptr<OverlayMirror> mirror_;
    std::vector<std::string> pending_;
    bool loaded_ = false;
    bool editingText_ = false;
};

}
