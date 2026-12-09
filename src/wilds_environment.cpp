#include "wilds_environment.hpp"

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

fs::path find_steam_wilds()
{
    const auto steam = steam_path();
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
        const auto candidate = fs::u8path(vdf_path(entry[1].str()));
        if (candidate.is_absolute())
            libraries.push_back(candidate);
    }
    const std::regex directory(R"vdf("installdir"[ \t]+"([^"\\/\r\n]{1,255})")vdf");
    for (const auto &root : libraries)
    {
        const auto apps = root / L"steamapps";
        const auto manifest = read_config(apps / L"appmanifest_2246340.acf");
        std::smatch entry;
        if (!std::regex_search(manifest, entry, directory) || entry[1] == "." || entry[1] == "..")
            continue;
        const auto candidate = apps / L"common" / fs::u8path(entry[1].str());
        if (lut_baker::has_wilds_rehydrated(candidate))
            return candidate;
    }
    return {};
}
}

namespace lut_baker
{
bool has_wilds_rehydrated(const fs::path &directory)
{
    return !directory.empty() && regular_file(directory / L"MonsterHunterWilds.exe") &&
        regular_file(directory / L"reframework/autorun/WildsRehydrated.lua") &&
        regular_file(directory / L"reframework/autorun/WildsRehydrated/custom_luts.lua");
}

wilds_environment detect_wilds()
{
    wilds_environment result;
    const auto executable = host_image();
    result.in_wilds = _wcsicmp(executable.filename().c_str(), L"MonsterHunterWilds.exe") == 0;
    result.game_directory = result.in_wilds ? executable.parent_path() : find_steam_wilds();
    if (has_wilds_rehydrated(result.game_directory))
        result.rehydrated_directory = result.game_directory / L"natives/STM/wilds_rehydrated/custom_lut";
    return result;
}

std::string wilds_authoring_warning(const wilds_environment &environment, const bool hdr_output)
{
    if (!environment.in_wilds)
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
