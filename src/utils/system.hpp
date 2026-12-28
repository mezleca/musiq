#pragma once

#include <filesystem>

namespace utils {
    std::filesystem::path get_app_dir();
    std::filesystem::path get_downloads_dir();
} // namespace utils
