#include "texture_destination.hpp"

#include <Windows.h>

#include <algorithm>
#include <string_view>
#include <utility>

namespace fs = std::filesystem;

namespace lut_baker
{
std::string environment_value(const std::string &name)
{
    const auto key = fs::u8path(name);
    const DWORD required = GetEnvironmentVariableW(key.c_str(), nullptr, 0);
    if (!required)
        return {};
    std::wstring value(required, L'\0');
    const DWORD copied = GetEnvironmentVariableW(key.c_str(), value.data(), required);
    if (!copied || copied >= required)
        return {};
    value.resize(copied);
    return fs::path(value).u8string();
}

std::vector<std::string> split_config_list(const char *value, const std::size_t size)
{
    std::vector<std::string> entries;
    if (!value)
        return entries;

    // ReShade already unescaped commas. Only embedded NULs separate entries.
    const std::string_view data(value, size);
    for (std::size_t start = 0; start < size;)
    {
        const auto end = data.find('\0', start);
        if (end != start)
            entries.emplace_back(data.substr(start, end - start));
        if (end == std::string_view::npos)
            break;
        start = end + 1;
    }
    return entries;
}

static std::string expand_search_path(std::string_view input, const environment_lookup &lookup)
{
    std::string result;
    while (!input.empty())
    {
        const auto start = input.find('%');
        if (start == std::string_view::npos)
            break;
        const auto end = input.find('%', start + 1);
        if (end == std::string_view::npos)
            break;

        result += input.substr(0, start);
        const auto macro = input.substr(start + 1, end - start - 1);
        input.remove_prefix(end + 1);
        if (macro.empty())
        {
            result += '%';
            continue;
        }

        const auto colon = macro.find(':');
        const auto value = lookup(std::string(macro.substr(0, colon)));
        if (colon == std::string_view::npos)
            result += value;
        else
        {
            // Only the first dollar sign in a macro parameter is substituted.
            std::string parameter(macro.substr(colon + 1));
            const auto marker = parameter.find('$');
            if (marker != std::string::npos)
                parameter.replace(marker, 1, value);
            result += parameter;
        }
    }
    result += input;
    return result;
}

std::vector<texture_search_path> resolve_texture_search_paths(const std::vector<std::string> &entries,
    const fs::path &base, const environment_lookup &lookup)
{
    std::vector<texture_search_path> result;
    for (const auto &entry : entries)
    {
        try
        {
            auto path = fs::u8path(entry);
            const bool recursive = path.filename() == L"**";
            if (recursive)
                path.remove_filename();
            if (path.empty())
                continue;
            path = fs::u8path(expand_search_path(path.u8string(), lookup));
            if (path.is_relative())
                path = base / path;

            std::error_code error;
            auto directory = fs::canonical(path, error);
            if (error || !fs::is_directory(directory, error))
                continue;
            directory.make_preferred();
            result.push_back({entry, directory, recursive, directory.u8string()});
        }
        catch (const std::system_error &)
        {
            // A malformed path should not hide the rest of the search list.
        }
    }
    return result;
}

void texture_destination::refresh(std::vector<texture_search_path> updated)
{
    const auto previous = chosen < paths.size() ? paths[chosen].directory : fs::path {};
    std::vector<texture_search_path> unique;
    for (const auto &path : updated)
        if (std::none_of(unique.begin(), unique.end(), [&](const auto &item) { return item.directory == path.directory; }))
            unique.push_back(path);

    searches = std::move(updated);
    paths = std::move(unique);
    chosen = 0;
    (void)select(previous);
}

bool texture_destination::select(const fs::path &directory)
{
    for (std::size_t i = 0; i < paths.size(); ++i)
        if (paths[i].directory == directory)
        {
            chosen = i;
            return true;
        }
    return false;
}

std::size_t texture_destination::search_index() const
{
    if (chosen < paths.size())
        for (std::size_t i = 0; i < searches.size(); ++i)
            if (searches[i].directory == paths[chosen].directory)
                return i;
    return searches.size();
}

texture_load_message describe_texture_load(const texture_lookup &lookup)
{
    if (lookup.incomplete)
        return { "The LUT was saved. The baker couldn't check all earlier texture search paths. Look for a file with the same name in those folders before reloading effects.", nullptr };
    if (!lookup.match.empty())
        return { "The LUT was saved, but ReShade will load " + lookup.match.u8string() +
            " instead, because that folder comes first in the texture search paths. "
            "Export under a different name, set that name in your shader and select Reload on the Home tab.", nullptr };
    return { {}, "Set your shader to use this file name, then select Reload on ReShade's Home tab." };
}

texture_lookup find_shadowing_texture(const std::vector<texture_search_path> &paths, const std::size_t chosen,
    const fs::path &filename, std::size_t entry_limit) noexcept
{
    try
    {
        if (chosen >= paths.size() || filename.empty() || filename.has_parent_path())
            return { {}, true };
        const auto output = paths[chosen].directory / filename;
        const auto probe = [&](const fs::path &directory) -> texture_lookup {
            const auto candidate = directory / filename;
            std::error_code error;
            if (!fs::is_regular_file(candidate, error))
                return { {}, error && error != std::errc::no_such_file_or_directory };
            if (fs::equivalent(candidate, output, error))
                return { output, false };
            return { candidate, false };
        };
        for (std::size_t i = 0; i < chosen; ++i)
        {
            const auto &path = paths[i];
            auto hit = probe(path.directory);
            if (hit.incomplete || !hit.match.empty())
                return hit.match == output ? texture_lookup {} : hit;
            if (!path.recursive)
                continue;

            // An earlier recursive path may reach the chosen file itself.
            for (const auto &entry : fs::recursive_directory_iterator(path.directory))
            {
                if (entry_limit == 0)
                    return { {}, true };
                --entry_limit;
                if (!entry.is_directory())
                    continue;
                hit = probe(entry.path());
                if (hit.incomplete || !hit.match.empty())
                    return hit.match == output ? texture_lookup {} : hit;
            }
        }
        return {};
    }
    catch (const std::exception &)
    {
        return { {}, true };
    }
}
}
