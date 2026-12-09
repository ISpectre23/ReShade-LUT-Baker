#pragma once

#include "export_settings.hpp"

#include <filesystem>
#include <string>

namespace lut_baker
{
struct rehydrated_environment
{
    output_format format = output_format::cube;
    bool in_game = false;
    std::filesystem::path game_directory;
    std::filesystem::path rehydrated_directory;
};

[[nodiscard]] rehydrated_environment detect_rehydrated(output_format format);
[[nodiscard]] rehydrated_environment detect_rehydrated(output_format format,
    const std::filesystem::path &executable, const std::filesystem::path &steam);
[[nodiscard]] bool has_rehydrated(output_format format, const std::filesystem::path &directory);
[[nodiscard]] bool show_rehydrated_destination(output_format format, const rehydrated_environment &environment) noexcept;
[[nodiscard]] std::string wilds_authoring_warning(const rehydrated_environment &environment, bool hdr_output);
}
