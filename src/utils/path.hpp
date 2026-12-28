#pragma once

#include <filesystem>
#include <string>
#include <string_view>

namespace utils::path {
    std::filesystem::path from_resources(const std::filesystem::path& relative_path);
    std::string to_utf8(const std::filesystem::path& path);
    std::filesystem::path from_utf8(std::string_view path);
} // namespace utils::path
