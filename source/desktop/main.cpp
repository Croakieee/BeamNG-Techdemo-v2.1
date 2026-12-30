#include "desktop/application.h"
#include "platform/file_system.h"
#include "render/gl/gl_functions.h"

#include <SDL3/SDL_filesystem.h>
#include <SDL3/SDL_hints.h>
#include <SDL3/SDL_init.h>
#include <SDL3/SDL_main.h>
#include <SDL3/SDL_messagebox.h>

#include <filesystem>
#include <string>

namespace {

constexpr const char* kName = "BeamNG Techdemo";
constexpr int kWidth = 1280;
constexpr int kHeight = 720;
constexpr int kSmallestWidth = 800;
constexpr int kSmallestHeight = 500;

int fail(const std::string& reason)
{
    SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, kName, reason.c_str(), nullptr);
    return 1;
}

std::string withoutSlash(std::string path)
{
    while (path.size() > 1 && (path.back() == '/' || path.back() == '\\'))
        path.pop_back();
    return path;
}

std::string userDirectory()
{
    char* path = SDL_GetPrefPath(nullptr, kName);
    const std::string result = path ? withoutSlash(path) : "";
    SDL_free(path);
    return result;
}

int play(const std::string& programDirectory)
{
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 4);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 5);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
    SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 0);
    SDL_Window* window = SDL_CreateWindow(kName, kWidth, kHeight, SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY);
    if (!window)
        return fail(SDL_GetError());
    SDL_SetWindowMinimumSize(window, kSmallestWidth, kSmallestHeight);
    SDL_GLContext context = SDL_GL_CreateContext(window);
    if (!context || !beamng::gl::loadFunctions(SDL_GL_GetProcAddress)) {
        SDL_DestroyWindow(window);
        return fail("The graphics driver does not support OpenGL 4.5.");
    }
    beamng::Application(window, programDirectory + "/shaders").run();
    SDL_GL_DestroyContext(context);
    SDL_DestroyWindow(window);
    return 0;
}

}

int main(int argc, char** argv)
{
    if (const int result = beamng::PageOverlay::runHelper(argc, argv); result >= 0)
        return result;
    const char* base = SDL_GetBasePath();
    const std::string programDirectory = withoutSlash(base ? base : ".");
    std::error_code error;
    std::filesystem::current_path(programDirectory + "/game", error);
    if (error)
        return fail("The game folder is missing.");
    const std::string ownFiles = userDirectory();
    beamng::files::setUserDirectory(ownFiles);
    SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "x11,wayland,windows");
    SDL_SetHint("SDL_VIDEO_X11_XINPUT2", "0");
    SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "0");
    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_GAMEPAD))
        return fail(SDL_GetError());
    int result = 1;
    if (beamng::PageOverlay::start(argc, argv, programDirectory, ownFiles + "/browser")) {
        result = play(programDirectory);
        beamng::PageOverlay::stop();
    } else {
        fail("The menu could not be started.");
    }
    SDL_Quit();
    return result;
}
