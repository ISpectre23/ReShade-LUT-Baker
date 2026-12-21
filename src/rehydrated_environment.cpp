#include "rehydrated_environment.hpp"

#include <Windows.h>

#include <fstream>
#include <sstream>
#include <regex>
#include <string_view>
#include <vector>

namespace
{
namespace fs = std::filesystem;

std::string read_config(const fs::path &path)
{
    // Keep config reads bounded, including Steam's library list.
    constexpr std::size_t limit = 1024 * 1024;
    std::ifstream input(path, std::ios::binary | std::ios::ate);
    const auto length = input.tellg();
    if (!input || length <= 0 || length > static_cast<std::streamoff>(limit))
        return {};
    std::string data(static_cast<std::size_t>(length), '\0');
    input.seekg(0);
    if (!input.read(data.data(), static_cast<std::streamsize>(data.size())))
        return {};
    return data;
}

bool regular_file(const fs::path &path)
{
    std::error_code error;
    return fs::is_regular_file(path, error);
}

fs::path host_image()
{
    std::wstring path(32768, L'\0');
    const DWORD length = GetModuleFileNameW(nullptr, path.data(), static_cast<DWORD>(path.size()));
    return length != 0 && length < path.size() ? fs::path(path.substr(0, length)) : fs::path {};
}

fs::path steam_path()
{
    std::wstring path(32768, L'\0');
    DWORD size = static_cast<DWORD>(path.size() * sizeof(wchar_t));
    if (RegGetValueW(HKEY_CURRENT_USER, L"Software\\Valve\\Steam", L"SteamPath", RRF_RT_REG_SZ,
        nullptr, path.data(), &size) != ERROR_SUCCESS || size < sizeof(wchar_t))
        return {};
    path.resize(size / sizeof(wchar_t) - 1);
    return path;
}

std::string vdf_path(std::string_view input)
{
    std::string output;
    while (!input.empty())
    {
        const char ch = input.front();
        input.remove_prefix(1);
        if (ch == '\\' && !input.empty() && (input.front() == '\\' || input.front() == '"'))
        {
            output += input.front();
            input.remove_prefix(1);
        }
        else
            output += ch;
    }
    return output;
}

struct rehydrated_game
{
    const wchar_t *executable;
    const wchar_t *manifest;
    const wchar_t *autorun;
    const wchar_t *custom_luts;
    const wchar_t *custom_directory;
};

const rehydrated_game *rehydrated_game_for(const lut_baker::output_format format)
{
    static constexpr rehydrated_game wilds {
        L"MonsterHunterWilds.exe", L"appmanifest_2246340.acf", L"reframework/autorun/WildsRehydrated.lua",
        L"reframework/autorun/WildsRehydrated/custom_luts.lua", L"natives/STM/wilds_rehydrated/custom_lut"
    };
    static constexpr rehydrated_game rise {
        L"MonsterHunterRise.exe", L"appmanifest_1446780.acf", L"reframework/autorun/RiseRehydrated.lua",
        L"reframework/autorun/RiseRehydrated/custom_luts.lua", L"natives/STM/rise_rehydrated/custom_lut"
    };
    switch (format)
    {
    case lut_baker::output_format::wilds_tex: return &wilds;
    case lut_baker::output_format::rise_tex: return &rise;
    default: return nullptr;
    }
}

bool has_rehydrated_files(const rehydrated_game &game, const fs::path &directory)
{
    return !directory.empty() && regular_file(directory / game.executable) &&
        regular_file(directory / game.autorun) && regular_file(directory / game.custom_luts);
}

// Steam stores UTF-8 paths. A malformed entry should not hide later libraries.
fs::path steam_entry(const std::string &text)
{
    if (text.empty() || text.find('\0') != std::string::npos ||
        !MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text.data(), static_cast<int>(text.size()), nullptr, 0))
        return {};
    return fs::u8path(text);
}

fs::path find_steam_game(const rehydrated_game &game, const fs::path &steam)
{
    if (steam.empty())
        return {};
    std::vector<fs::path> libraries { steam };
    std::istringstream list(read_config(steam / L"steamapps/libraryfolders.vdf"));
    const std::regex library(R"vdf("path"[ \t]+"((?:[^"\\\r\n]|\\[^\r\n])*)")vdf");
    for (std::string line; std::getline(list, line);)
    {
        std::smatch entry;
        if (line.size() > 4096 || !std::regex_search(line, entry, library))
            continue;
        const auto candidate = steam_entry(vdf_path(entry[1].str()));
        if (candidate.is_absolute())
            libraries.push_back(candidate);
    }
    const std::regex directory(R"vdf("installdir"[ \t]+"([^"\\/\r\n]{1,255})")vdf");
    fs::path installed_game;
    for (const auto &root : libraries)
    {
        const auto apps = root / L"steamapps";
        const auto manifest = read_config(apps / game.manifest);
        std::smatch entry;
        if (!std::regex_search(manifest, entry, directory) || entry[1] == "." || entry[1] == "..")
            continue;
        const auto folder = steam_entry(entry[1].str());
        if (folder.empty() || folder.has_root_name())
            continue;
        const auto candidate = apps / L"common" / folder;
        if (has_rehydrated_files(game, candidate))
            return candidate;
        if (installed_game.empty() && regular_file(candidate / game.executable))
            installed_game = candidate;
    }
    return installed_game;
}
}

namespace lut_baker
{
bool has_rehydrated(const output_format format, const fs::path &directory)
{
    const auto *game = rehydrated_game_for(format);
    return game != nullptr && has_rehydrated_files(*game, directory);
}

bool show_rehydrated_destination(const output_format format, const rehydrated_environment &environment) noexcept
{
    return (format == output_format::rise_tex || format == output_format::wilds_tex) &&
        format == environment.format && !environment.rehydrated_directory.empty();
}

rehydrated_environment detect_rehydrated(const output_format format)
try
{
    const auto *game = rehydrated_game_for(format);
    if (game == nullptr)
        return {};
    const auto executable = host_image();
    const bool in_game = _wcsicmp(executable.filename().c_str(), game->executable) == 0;
    return detect_rehydrated(format, executable, in_game ? fs::path {} : steam_path());
}
catch (const std::exception &)
{
    // Detection is optional. Leave the normal output folder available.
    return {};
}

rehydrated_environment detect_rehydrated(const output_format format, const fs::path &executable, const fs::path &steam)
{
    rehydrated_environment result;
    const auto *game = rehydrated_game_for(format);
    if (game == nullptr)
        return result;
    result.format = format;
    result.in_game = _wcsicmp(executable.filename().c_str(), game->executable) == 0;
    result.game_directory = result.in_game ? executable.parent_path() : find_steam_game(*game, steam);
    result.game_directory.make_preferred();
    if (has_rehydrated_files(*game, result.game_directory))
    {
        result.rehydrated_directory = result.game_directory / game->custom_directory;
        result.rehydrated_directory.make_preferred();
    }
    return result;
}

std::string wilds_authoring_warning(const rehydrated_environment &environment, const bool hdr_output)
{
    if (environment.format != output_format::wilds_tex || !environment.in_game)
        return {};

    wchar_t hdr[16] {};
    GetPrivateProfileStringW(L"Graphics", L"HDRMode", L"", hdr, static_cast<DWORD>(std::size(hdr)),
        (environment.game_directory / L"config.ini").c_str());
    std::string warning;
    if (hdr_output || _wcsicmp(hdr, L"True") == 0 || _wcsicmp(hdr, L"On") == 0 || wcscmp(hdr, L"1") == 0)
        warning = "Wilds is in HDR. Switch to SDR before grading.";
    else if (_wcsicmp(hdr, L"False") != 0 && _wcsicmp(hdr, L"Off") != 0 && wcscmp(hdr, L"0") != 0)
        warning = "Could not read the saved HDR setting. Check that Wilds is in SDR.";

    if (!warning.empty())
        warning += ' ';
    warning += "The baker cannot see the active LUT or the brightness sliders. Check that Neutral is active and brightness is minimum 0/20, maximum 20/20, middle 10/20.";
    return warning;
}
}
