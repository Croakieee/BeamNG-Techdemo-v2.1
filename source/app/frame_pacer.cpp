#include "app/frame_pacer.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <utility>

namespace beamng {

namespace {

constexpr int kSlowestRate = 50;
constexpr std::array<double, 5> kRenderScales{1.0, 0.85, 0.72, 0.61, 0.5};
constexpr double kAverageWeight = 0.1;
constexpr double kOverload = 0.95;
constexpr double kRelaxedRate = 1.35;
constexpr double kRelaxedScale = 0.85;
constexpr double kOverloadedSeconds = 0.75;
constexpr int kRelaxedSeconds = 4;
constexpr int kLongestRelaxedSeconds = 256;
constexpr double kSettlingSeconds = 2.0;
constexpr double kLongestPause = 0.25;
constexpr double kSafeMargin = 0.25;
constexpr double kCrowdedWait = 0.5;
constexpr int kShortestPatience = 12;
constexpr int kLongestPatience = 3072;
constexpr double kCalmSeconds = 5.0;

}

void FramePacer::setRefreshRate(int refreshesPerSecond)
{
    refreshRate_ = std::max(refreshesPerSecond, 1);
    divisor_ = 1;
    scaleStep_ = 0;
    relaxedSeconds_ = kRelaxedSeconds;
    spedUp_ = false;
    unshownTime_ = 0.0;
    overloadedFrames_ = 0;
    relaxedFrames_ = 0;
}

double FramePacer::renderScale() const
{
    return kRenderScales[static_cast<std::size_t>(scaleStep_)];
}

FramePlan FramePacer::plan(double nextRefresh)
{
    const double slot = 1.0 / static_cast<double>(framesPerSecond());
    const double spare = divisor_ > 1 ? slot + 1.0 / static_cast<double>(refreshRate_) : slot;
    const double showAt = nextRefresh + spare;
    const double passed = showAt - std::exchange(previousShow_, showAt);
    const FramePlan result{passed, showAt - kSafeMargin / static_cast<double>(refreshRate_)};
    if (passed > kLongestPause) {
        unshownTime_ = 0.0;
        settledAt_ = showAt + kSettlingSeconds;
        return result;
    }
    unshownTime_ += passed;
    const double duration = std::max(std::round(unshownTime_ / slot), 1.0) * slot;
    unshownTime_ = std::clamp(unshownTime_ - duration, -slot, slot);
    return {duration, result.showAt};
}

void FramePacer::adjust(double drawingTime)
{
    if (previousShow_ < settledAt_) {
        averageDrawingTime_ = drawingTime;
        return;
    }
    averageDrawingTime_ += (drawingTime - averageDrawingTime_) * kAverageWeight;
    const double slot = 1.0 / static_cast<double>(framesPerSecond());
    overloadedFrames_ = averageDrawingTime_ > slot * kOverload ? overloadedFrames_ + 1 : 0;
    if (overloadedFrames_ > kOverloadedSeconds * framesPerSecond()) {
        overloadedFrames_ = 0;
        relaxedFrames_ = 0;
        slowDown();
        return;
    }
    if (scaleStep_ == 0 && divisor_ == 1)
        return;
    double fasterLoad = 0.0;
    if (scaleStep_ > 0) {
        const double growth = kRenderScales[static_cast<std::size_t>(scaleStep_ - 1)] / renderScale();
        fasterLoad = averageDrawingTime_ * growth * growth / slot;
    } else {
        fasterLoad = averageDrawingTime_ * static_cast<double>(refreshRate_) / static_cast<double>(divisor_ - 1);
    }
    relaxedFrames_ = fasterLoad < (scaleStep_ > 0 ? kRelaxedScale : kRelaxedRate) ? relaxedFrames_ + 1 : 0;
    if (relaxedFrames_ <= relaxedSeconds_ * framesPerSecond())
        return;
    relaxedFrames_ = 0;
    speedUp();
}

bool FramePacer::holdFrame(double waitingTime)
{
    const double slot = 1.0 / static_cast<double>(framesPerSecond());
    crowdedFrames_ = waitingTime > slot * kCrowdedWait ? crowdedFrames_ + 1 : 0;
    if (previousShow_ - heldAt_ > kCalmSeconds && crowdedFrames_ == 0)
        patience_ = kShortestPatience;
    if (crowdedFrames_ < patience_)
        return false;
    crowdedFrames_ = 0;
    patience_ = std::min(patience_ * 2, kLongestPatience);
    previousShow_ += slot;
    heldAt_ = previousShow_;
    return true;
}

void FramePacer::slowDown()
{
    if (std::exchange(spedUp_, false))
        relaxedSeconds_ = std::min(relaxedSeconds_ * 2, kLongestRelaxedSeconds);
    if (refreshRate_ / (divisor_ + 1) >= kSlowestRate) {
        ++divisor_;
    } else if (scaleStep_ + 1 < static_cast<int>(kRenderScales.size())) {
        ++scaleStep_;
    }
}

void FramePacer::speedUp()
{
    spedUp_ = true;
    if (scaleStep_ > 0)
        --scaleStep_;
    else
        --divisor_;
}

}
