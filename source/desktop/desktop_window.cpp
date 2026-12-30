#include "desktop/desktop_window.h"

#include "render/gl/gl_functions.h"

#include <SDL3/SDL_messagebox.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <set>
#include <tuple>
#include <utility>

namespace beamng {

namespace {

constexpr int kFastestRate = 240;
constexpr int kDefaultRefreshRate = 60;
constexpr int kSmallestWidth = 800;
constexpr int kSmallestHeight = 500;
constexpr int kKilobytesPerMegabyte = 1024;
constexpr GLenum kNvidiaDedicatedMemory = 0x9047;
constexpr GLenum kAmdTextureMemory = 0x87FC;

int rateOf(const SDL_DisplayMode* mode)
{
    return mode && mode->refresh_rate > 0.0f ? static_cast<int>(std::lround(mode->refresh_rate)) : kDefaultRefreshRate;
}

std::string nameOf(SDL_DisplayID display)
{
    const char* name = SDL_GetDisplayName(display);
    return name ? name : "";
}

std::vector<SDL_DisplayID> listDisplays()
{
    int count = 0;
    SDL_DisplayID* found = SDL_GetDisplays(&count);
    std::vector<SDL_DisplayID> displays(found, found + (found ? count : 0));
    SDL_free(found);
    return displays;
}

}

DesktopWindow::DesktopWindow(SDL_Window* window, PageOverlay::MessageHandler handler) : window_(window), overlay_(window, std::move(handler))
{
    mode_ = videoMode();
    pacer_.setRefreshRate(std::clamp(mode_.refreshRate, 1, kFastestRate));
}

void DesktopWindow::confirm(const std::string& title, const std::string& question, std::function<void()> accepted)
{
    pendingQuestion_ = [this, title, question, accepted = std::move(accepted)] {
        const std::array<SDL_MessageBoxButtonData, 2> buttons{{{SDL_MESSAGEBOX_BUTTON_ESCAPEKEY_DEFAULT, 0, "No"}, {SDL_MESSAGEBOX_BUTTON_RETURNKEY_DEFAULT, 1, "Yes"}}};
        SDL_MessageBoxData box{};
        box.window = window_;
        box.title = title.c_str();
        box.message = question.c_str();
        box.numbuttons = static_cast<int>(buttons.size());
        box.buttons = buttons.data();
        int answer = 0;
        if (SDL_ShowMessageBox(&box, &answer) && answer == 1)
            accepted();
    };
}

bool DesktopWindow::askPending()
{
    const std::function<void()> question = std::exchange(pendingQuestion_, nullptr);
    if (question)
        question();
    return question != nullptr;
}

SDL_DisplayID DesktopWindow::displayNamed(const std::string& name) const
{
    for (const SDL_DisplayID display : listDisplays()) {
        if (nameOf(display) == name)
            return display;
    }
    return SDL_GetDisplayForWindow(window_);
}

std::vector<std::string> DesktopWindow::displays() const
{
    std::vector<std::string> names;
    for (const SDL_DisplayID display : listDisplays())
        names.push_back(nameOf(display));
    return names;
}

std::vector<VideoMode> DesktopWindow::videoModes(const std::string& display) const
{
    std::set<std::tuple<int, int, int>> unique;
    int count = 0;
    SDL_DisplayMode** modes = SDL_GetFullscreenDisplayModes(displayNamed(display), &count);
    for (int i = 0; i < count; ++i) {
        if (modes[i]->w >= kSmallestWidth && modes[i]->h >= kSmallestHeight)
            unique.insert({modes[i]->w, modes[i]->h, rateOf(modes[i])});
    }
    SDL_free(modes);
    std::vector<VideoMode> result;
    for (const auto& [width, height, rate] : unique) {
        VideoMode mode;
        mode.width = width;
        mode.height = height;
        mode.refreshRate = rate;
        result.push_back(mode);
    }
    return result;
}

VideoMode DesktopWindow::videoMode() const
{
    const SDL_DisplayID display = SDL_GetDisplayForWindow(window_);
    VideoMode mode = mode_;
    SDL_GetWindowSizeInPixels(window_, &mode.width, &mode.height);
    mode.refreshRate = rateOf(SDL_GetCurrentDisplayMode(display));
    mode.fullscreen = fullscreen();
    mode.display = nameOf(display);
    return mode;
}

void DesktopWindow::setVideoMode(const VideoMode& mode)
{
    const bool resized = mode.width != mode_.width || mode.height != mode_.height;
    mode_ = mode;
    const SDL_DisplayID display = displayNamed(mode.display);
    if (mode.fullscreen)
        enterFullscreen(display);
    else
        leaveFullscreen(display, resized);
    SDL_SyncWindow(window_);
    pacer_.setRefreshRate(std::clamp(rateOf(SDL_GetCurrentDisplayMode(SDL_GetDisplayForWindow(window_))), 1, kFastestRate));
    applySwapInterval();
    overlay_.resized();
}

void DesktopWindow::enterFullscreen(SDL_DisplayID display)
{
    SDL_DisplayMode closest{};
    const bool found = SDL_GetClosestFullscreenDisplayMode(display, mode_.width, mode_.height, static_cast<float>(mode_.refreshRate), true, &closest);
    SDL_SetWindowFullscreenMode(window_, found ? &closest : nullptr);
    SDL_SetWindowFullscreen(window_, true);
}

void DesktopWindow::leaveFullscreen(SDL_DisplayID display, bool resized)
{
    if (fullscreen()) {
        SDL_SetWindowFullscreen(window_, false);
        SDL_SyncWindow(window_);
        resized = true;
    }
    if (resized && mode_.width > 0 && mode_.height > 0) {
        const float density = SDL_GetWindowPixelDensity(window_);
        SDL_Rect area{};
        SDL_GetDisplayUsableBounds(display, &area);
        const int width = static_cast<int>(static_cast<float>(mode_.width) / density);
        const int height = static_cast<int>(static_cast<float>(mode_.height) / density);
        SDL_SetWindowSize(window_, area.w > 0 ? std::min(width, area.w) : width, area.h > 0 ? std::min(height, area.h) : height);
    }
    if (resized || display != SDL_GetDisplayForWindow(window_)) {
        const int centered = static_cast<int>(SDL_WINDOWPOS_CENTERED_DISPLAY(display));
        SDL_SetWindowPosition(window_, centered, centered);
    }
}

void DesktopWindow::applySwapInterval()
{
    const int interval = mode_.verticalSync ? std::max(mode_.refreshRate / std::max(pacer_.framesPerSecond(), 1), 1) : 0;
    if (std::exchange(swapInterval_, interval) != interval)
        SDL_GL_SetSwapInterval(interval);
}

void DesktopWindow::resized()
{
    mode_ = videoMode();
    overlay_.resized();
}

FramePlan DesktopWindow::planFrame(double measured, double now)
{
    return mode_.verticalSync ? pacer_.plan(now) : FramePlan{measured, 0.0};
}

void DesktopWindow::balance(double drawingTime)
{
    if (!mode_.verticalSync)
        return;
    pacer_.adjust(drawingTime);
    applySwapInterval();
}

int DesktopWindow::videoMemory() const
{
    std::array<GLint, 4> kilobytes{};
    if (SDL_GL_ExtensionSupported("GL_NVX_gpu_memory_info"))
        glGetIntegerv(kNvidiaDedicatedMemory, kilobytes.data());
    else if (SDL_GL_ExtensionSupported("GL_ATI_meminfo"))
        glGetIntegerv(kAmdTextureMemory, kilobytes.data());
    return kilobytes[0] / kKilobytesPerMegabyte;
}

}
