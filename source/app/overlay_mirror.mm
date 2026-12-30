#include "app/overlay_mirror.h"

#include <sstream>

namespace beamng {

namespace {

constexpr double kPointerRest = 1.5;
constexpr double kPicturePeriod = 1.0 / 20.0;
constexpr int kStillPeriod = 8;
constexpr int kHidingFrames = 3;

id<MTLTexture> textureFrom(NSImage* image, id<MTLDevice> device)
{
    CGImageRef source = [image CGImageForProposedRect:nil context:nil hints:nil];
    const std::size_t width = source ? CGImageGetWidth(source) : 0;
    const std::size_t height = source ? CGImageGetHeight(source) : 0;
    if (width == 0 || height == 0)
        return nil;
    std::vector<std::uint8_t> pixels(width * height * 4);
    CGColorSpaceRef colorSpace = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
    CGContextRef context = CGBitmapContextCreate(pixels.data(), width, height, 8, width * 4, colorSpace,
                                                 static_cast<CGBitmapInfo>(kCGImageAlphaPremultipliedFirst) | kCGBitmapByteOrder32Little);
    CGContextSetBlendMode(context, kCGBlendModeCopy);
    CGContextDrawImage(context, CGRectMake(0.0, 0.0, static_cast<CGFloat>(width), static_cast<CGFloat>(height)), source);
    CGContextRelease(context);
    CGColorSpaceRelease(colorSpace);
    MTLTextureDescriptor* description = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatBGRA8Unorm width:width height:height mipmapped:NO];
    id<MTLTexture> texture = [device newTextureWithDescriptor:description];
    [texture replaceRegion:MTLRegionMake2D(0, 0, width, height) mipmapLevel:0 withBytes:pixels.data() bytesPerRow:width * 4];
    return texture;
}

}

struct OverlayMirror::State {
    struct Region {
        CGRect area{};
        bool moving = false;
        id<MTLTexture> texture = nil;
    };

    std::vector<Region> regions;
    std::vector<OverlayPicture> pictures;
    int version = 0;
    int waiting = 0;

    bool complete() const
    {
        for (const Region& region : regions) {
            if (!region.texture)
                return false;
        }
        return true;
    }
};

OverlayMirror::OverlayMirror(WKWebView* view, id<MTLDevice> device) : view_(view), device_(device), state_(std::make_shared<State>())
{
}

void OverlayMirror::reset()
{
    description_.clear();
    state_->regions.clear();
    ++state_->version;
    busy_ = true;
}

void OverlayMirror::setRegions(const std::string& description)
{
    if (description == description_)
        return;
    description_ = description;
    std::vector<State::Region> regions;
    std::istringstream stream(description);
    double x = 0.0;
    double y = 0.0;
    double width = 0.0;
    double height = 0.0;
    int moving = 0;
    while (stream >> x >> y >> width >> height >> moving)
        regions.push_back({CGRectMake(x, y, width, height), moving != 0, nil});
    state_->regions = std::move(regions);
    ++state_->version;
    round_ = 0;
}

bool OverlayMirror::wantsPage(double now) const
{
    return !active_ || (state_->waiting == 0 && now - lastTaken_ >= kPicturePeriod);
}

const std::vector<OverlayPicture>& OverlayMirror::pictures() const
{
    static const std::vector<OverlayPicture> none;
    return active_ ? state_->pictures : none;
}

void OverlayMirror::update(bool allowed, double now)
{
    const bool wanted = allowed && !busy_ && now - lastPointerUse_ > kPointerRest;
    if (!wanted) {
        active_ = false;
        activeFrames_ = 0;
        state_->pictures.clear();
        view_.alphaValue = 1.0;
        return;
    }
    if (state_->waiting == 0 && now - lastTaken_ >= kPicturePeriod)
        take(now);
    if (!state_->complete())
        return;
    active_ = true;
    state_->pictures.clear();
    const CGSize size = view_.bounds.size;
    for (const State::Region& region : state_->regions) {
        state_->pictures.push_back({region.texture, simd_make_float4(static_cast<float>(region.area.origin.x / size.width), static_cast<float>(region.area.origin.y / size.height),
                                                                     static_cast<float>(region.area.size.width / size.width), static_cast<float>(region.area.size.height / size.height))});
    }
    if (activeFrames_ < kHidingFrames && ++activeFrames_ == kHidingFrames)
        view_.alphaValue = 0.0;
}

void OverlayMirror::take(double now)
{
    lastTaken_ = now;
    const bool everything = round_++ % kStillPeriod == 0;
    const int version = state_->version;
    const std::shared_ptr<State> state = state_;
    id<MTLDevice> device = device_;
    for (std::size_t i = 0; i < state->regions.size(); ++i) {
        const State::Region& region = state->regions[i];
        if (!everything && !region.moving && region.texture)
            continue;
        WKSnapshotConfiguration* configuration = [WKSnapshotConfiguration new];
        configuration.rect = region.area;
        configuration.afterScreenUpdates = NO;
        ++state->waiting;
        [view_ takeSnapshotWithConfiguration:configuration completionHandler:^(NSImage* image, NSError*) {
            --state->waiting;
            if (!image || state->version != version)
                return;
            if (id<MTLTexture> texture = textureFrom(image, device))
                state->regions[i].texture = texture;
        }];
    }
}

}
