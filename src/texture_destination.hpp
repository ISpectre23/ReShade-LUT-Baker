#pragma once

#include <cstddef>
#include <filesystem>
#include <functional>
#include <string>
#include <vector>

namespace lut_baker
{
struct texture_search_path
{
    std::string entry;
    std::filesystem::path directory;
    bool recursive = false;
    std::string display;
};

using environment_lookup = std::function<std::string(const std::string &)>;

[[nodiscard]] std::string environment_value(const std::string &name);
[[nodiscard]] std::vector<std::string> split_config_list(const char *value, std::size_t size);
[[nodiscard]] std::vector<texture_search_path> resolve_texture_search_paths(const std::vector<std::string> &entries,
    const std::filesystem::path &base, const environment_lookup &lookup = environment_value);

struct texture_destination
{
    // The combo shows one item per folder. Search keeps repeated entries
    // because a later recursive search can have a different priority.
    std::vector<texture_search_path> paths;
    std::vector<texture_search_path> searches;
    std::size_t chosen = 0;

    void refresh(std::vector<texture_search_path> updated);
    [[nodiscard]] bool select(const std::filesystem::path &directory);
    [[nodiscard]] std::size_t search_index() const;
};

inline constexpr char texture_path_missing[] =
    "The texture search path no longer exists. Choose another destination or check ReShade's texture search paths.";

struct texture_lookup
{
    std::filesystem::path match;
    bool incomplete = false;
};

[[nodiscard]] texture_lookup find_shadowing_texture(const std::vector<texture_search_path> &paths,
    std::size_t chosen, const std::filesystem::path &filename, std::size_t entry_limit) noexcept;
}
