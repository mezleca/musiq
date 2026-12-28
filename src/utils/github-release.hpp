#pragma once

#include <filesystem>
#include <stop_token>
#include <string>
#include <vector>

namespace utils {
    struct BinaryItem {
        std::string name;
        std::string checksum;
        std::string executable_name;
    };

    struct BinaryRequest {
        std::vector<std::filesystem::path> install(std::stop_token stop = {}) const;

        std::string release_url;
        std::vector<BinaryItem> items;
    };
} // namespace utils
