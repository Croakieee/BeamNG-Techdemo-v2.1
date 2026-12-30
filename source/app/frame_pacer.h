#pragma once

namespace beamng {

struct FramePlan {
    double duration = 0.0;
    double showAt = 0.0;
};

class FramePacer {
public:
    void setRefreshRate(int refreshesPerSecond);
    FramePlan plan(double nextRefresh);
    void adjust(double drawingTime);
    bool holdFrame(double waitingTime);
    int framesPerSecond() const { return refreshRate_ / divisor_; }
    double renderScale() const;

private:
    void slowDown();
    void speedUp();

    int refreshRate_ = 60;
    int divisor_ = 1;
    int scaleStep_ = 0;
    double previousShow_ = 0.0;
    double unshownTime_ = 0.0;
    double settledAt_ = 0.0;
    double averageDrawingTime_ = 0.0;
    int overloadedFrames_ = 0;
    int relaxedFrames_ = 0;
    int relaxedSeconds_ = 4;
    bool spedUp_ = false;
    int crowdedFrames_ = 0;
    int patience_ = 12;
    double heldAt_ = 0.0;
};

}
