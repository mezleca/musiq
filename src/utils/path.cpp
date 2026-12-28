#include "path.hpp"

#include <stdexcept>
#include <SDL3/SDL_error.h>
#include <SDL3/SDL_filesystem.h>

std::string utils::path::to_utf8(const std::filesystem::path& path) {
    const auto bytes = path.u8string();
    return {bytes.begin(), bytes.end()};
}

std::filesystem::path utils::path::from_utf8(std::string_view path) {
    std::u8string bytes;
    bytes.reserve(path.size());
    for (const char character : path) {
        bytes.push_back(static_cast<char8_t>(character));
    }
    return std::filesystem::path(bytes);
}

std::filesystem::path utils::path::from_resources(const std::filesystem::path& relative_path) {
    static const auto root = [] {
        const char* base = SDL_GetBasePath();
        if (!base) {
            throw std::runtime_error(SDL_GetError());
        }

        const std::filesystem::path directory = from_utf8(base);
        if (std::filesystem::is_directory(directory / "resources")) {
            return directory / "resources";
        }

        return (directory / MUSIQ_INSTALLED_RESOURCE_ROOT / "resources").lexically_normal();
    }();

    return root / relative_path;
}
