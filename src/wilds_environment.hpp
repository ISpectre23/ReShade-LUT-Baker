#pragma once

#include <filesystem>
#include <string>

namespace lut_baker
{
struct wilds_environment
{
    bool in_wilds = false;
    std::filesystem::path game_directory;
    std::filesystem::path rehydrated_directory;
};

[[nodiscard]] wilds_environment detect_wilds();
[[nodiscard]] std::string wilds_authoring_warning(const wilds_environment &environment, bool hdr_output);
[[nodiscard]] bool has_wilds_rehydrated(const std::filesystem::path &directory);
}
