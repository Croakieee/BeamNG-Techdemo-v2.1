#pragma once

#include "render/overlay_picture.h"

#import <WebKit/WebKit.h>

#include <memory>
#include <string>
#include <vector>

namespace beamng {

class OverlayMirror {
public:
    OverlayMirror(WKWebView* view, id<MTLDevice> device);

    void setRegions(const std::string& description);
    void setBusy(bool busy) { busy_ = busy; }
    void pointerUsed(double now) { lastPointerUse_ = now; }
    void reset();
    void update(bool allowed, double now);
    bool active() const { return active_; }
    bool wantsPage(double now) const;
    const std::vector<OverlayPicture>& pictures() const;

private:
    struct State;

    void take(double now);

    WKWebView* view_;
    id<MTLDevice> device_;
    std::shared_ptr<State> state_;
    std::string description_;
    bool busy_ = false;
    bool active_ = false;
    int activeFrames_ = 0;
    int round_ = 0;
    double lastPointerUse_ = 0.0;
    double lastTaken_ = 0.0;
};

}
