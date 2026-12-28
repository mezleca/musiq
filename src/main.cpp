#include "app/app.hpp"
#include "utils/path.hpp"
#include "utils/log.hpp"

#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <exception>

int main(int, char**) {
    SDL_SetHint(SDL_HINT_APP_ID, "org.mezleca.musiq");
#if defined(__linux__)
    SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "wayland,x11");
#endif
    if (!SDL_Init(SDL_INIT_VIDEO)) {
        LOG_ERROR("[app] could not initialize SDL: {}", SDL_GetError());
        return 1;
    }

    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);

    SDL_Window* window = SDL_CreateWindow("musiq", 1280, 800, SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE);
    if (window == nullptr) {
        LOG_ERROR("[app] could not create window: {}", SDL_GetError());
        SDL_Quit();
        return 1;
    }

    if (!SDL_SetWindowMinimumSize(window, 640, 480)) {
        LOG_WARN("[window] could not set minimum size: {}", SDL_GetError());
    }

    const auto icon_path = utils::path::from_resources("icons/app/musiq.png").u8string();
    SDL_Surface* icon = SDL_LoadPNG(reinterpret_cast<const char*>(icon_path.c_str()));
    if (icon) {
        if (!SDL_SetWindowIcon(window, icon)) {
            LOG_WARN("[window] could not set icon: {}", SDL_GetError());
        }
        SDL_DestroySurface(icon);
    } else {
        LOG_WARN("[window] could not load icon: {}", SDL_GetError());
    }

    SDL_GLContext context = SDL_GL_CreateContext(window);
    if (context == nullptr) {
        LOG_ERROR("[app] could not create graphics context: {}", SDL_GetError());
        SDL_DestroyWindow(window);
        SDL_Quit();
        return 1;
    }

    SDL_GL_MakeCurrent(window, context);
    SDL_GL_SetSwapInterval(1);

    int status = 0;

    try {
        MusiqApp app(window, context);
        app.initialize();
    } catch (const std::exception& error) {
        status = 1;
        LOG_ERROR("failed to initialize: {}", error.what());
    }

    SDL_GL_DestroyContext(context);
    SDL_DestroyWindow(window);
    SDL_Quit();

    return status;
}
