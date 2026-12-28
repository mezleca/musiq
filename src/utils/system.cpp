#include "system.hpp"
#include "path.hpp"

#include <memory>
#include <stdexcept>
#include <SDL3/SDL_error.h>
#include <SDL3/SDL_filesystem.h>
#include <SDL3/SDL_stdinc.h>

std::filesystem::path utils::get_app_dir() {
    const std::unique_ptr<char, decltype(&SDL_free)> directory(SDL_GetPrefPath(nullptr, "musiq"), SDL_free);
    if (!directory) {
        throw std::runtime_error(SDL_GetError());
    }

    return utils::path::from_utf8(directory.get());
}

std::filesystem::path utils::get_downloads_dir() {
    if (const auto* downloads = SDL_GetUserFolder(SDL_FOLDER_DOWNLOADS)) {
        return utils::path::from_utf8(downloads);
    }
    if (const auto* home = SDL_GetUserFolder(SDL_FOLDER_HOME)) {
        return utils::path::from_utf8(home) / "Downloads";
    }
    return get_app_dir() / "Downloads";
}
