#include "rehydrated_environment.hpp"

#include <chrono>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string_view>

namespace
{
namespace fs = std::filesystem;
using namespace lut_baker;

void require(const bool ok, const char *message)
{
    if (!ok)
        throw std::runtime_error(message);
}

void write_fixture(const fs::path &path, const std::string_view contents)
{
    fs::create_directories(path.parent_path());
    std::ofstream output(path, std::ios::binary);
    output << contents;
    output.close();
    require(static_cast<bool>(output), "Could not write the test fixture.");
}

void check_rise_detection(const fs::path &root)
{
    const auto steam = root / "Steam";
    const auto library = root / "Steam Library";
    const auto rise_root = library / "steamapps/common/MonsterHunterRise";
    const auto main_rise_root = steam / "steamapps/common/MonsterHunterRise";
    const auto rise_executable = rise_root / "MonsterHunterRise.exe";
    const auto other_executable = root / "OtherGame.exe";
    const auto format = output_format::rise_tex;
    write_fixture(steam / "steamapps/libraryfolders.vdf", "\"path\" \"" + library.generic_u8string() + "\"\n");
    for (const auto &folder : { steam, library })
        write_fixture(folder / "steamapps/appmanifest_1446780.acf", "\"installdir\" \"MonsterHunterRise\"\n");
    write_fixture(main_rise_root / rise_executable.filename(), "");
    write_fixture(rise_executable, "");

    const auto unmodded = detect_rehydrated(format, rise_executable, steam);
    require(unmodded.in_game && unmodded.game_directory == rise_root && unmodded.rehydrated_directory.empty() &&
        !show_rehydrated_destination(format, unmodded), "No Rise destination before the mod is installed.");
    const auto unmodded_steam = detect_rehydrated(format, other_executable, steam);
    require(!unmodded_steam.in_game && unmodded_steam.game_directory == main_rise_root && unmodded_steam.rehydrated_directory.empty(),
        "Steam detects the game without offering an uninstalled mod.");

    write_fixture(rise_root / "reframework/autorun/RiseRehydrated.lua", "\x1bLua");
    require(!has_rehydrated(format, rise_root), "One script is insufficient to detect the mod.");
    write_fixture(rise_root / "reframework/autorun/RiseRehydrated/custom_luts.lua", "\x1bLua");
    require(has_rehydrated(format, rise_root), "Both scripts identify the mod without reading their contents.");

    const auto in_rise = detect_rehydrated(format, rise_executable, {});
    const auto from_steam = detect_rehydrated(format, other_executable, steam);
    const auto custom = rise_root / "natives/STM/rise_rehydrated/custom_lut";
    require(in_rise.in_game && in_rise.rehydrated_directory == custom &&
        !from_steam.in_game && from_steam.game_directory == rise_root && from_steam.rehydrated_directory == custom,
        "The active Rise process and a modded Steam library resolve the same custom LUT folder.");
    require(!fs::exists(custom), "Detection must not create the destination.");
    require(from_steam.game_directory.native().find(L'/') == std::wstring::npos &&
        from_steam.rehydrated_directory.native().find(L'/') == std::wstring::npos, "Both displayed paths use Windows separators.");
    require(show_rehydrated_destination(format, from_steam), "Rise offers a detected Rise destination.");
    for (const auto other : { output_format::cube, output_format::png, output_format::wilds_tex })
        require(!show_rehydrated_destination(other, from_steam), "Other formats do not offer the Rise destination.");
    write_fixture(steam / "steamapps/libraryfolders.vdf",
        "\"path\" \"C:/bad\xff\"\n\"path\" \"" + library.generic_u8string() + "\"\n");
    require(detect_rehydrated(format, other_executable, steam).game_directory == rise_root,
        "An invalid UTF-8 library must not hide a later game.");
    write_fixture(steam / "steamapps/appmanifest_1446780.acf", "\"installdir\" \"bad\xff\"\n");
    const auto unicode = fs::u8path(u8"Rise \u65e5");
    write_fixture(library / "steamapps/appmanifest_1446780.acf", "\"installdir\" \"" + unicode.u8string() + "\"\n");
    const auto game = library / "steamapps/common" / unicode;
    write_fixture(game / rise_executable.filename(), "");
    require(detect_rehydrated(format, other_executable, steam).game_directory == game,
        "An invalid manifest must not hide a later Unicode install folder.");
    require(!has_rehydrated(output_format::wilds_tex, rise_root), "Rise scripts do not satisfy Wilds detection.");
}
}

int main()
{
    const auto root = fs::temp_directory_path() / ("lut_baker_rehydrated_" +
        std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    try
    {
        require(fs::create_directory(root), "Could not reserve the test directory.");
        try
        {
            check_rise_detection(root);
        }
        catch (...)
        {
            std::error_code ignored;
            fs::remove_all(root, ignored);
            throw;
        }
        fs::remove_all(root);
        return 0;
    }
    catch (const std::exception &error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
