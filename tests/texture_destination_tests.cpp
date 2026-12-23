#include "texture_destination.hpp"
#include "png_lut.hpp"

#include <chrono>
#include <fstream>
#include <iostream>
#include <stdexcept>

namespace
{
namespace fs = std::filesystem;
using namespace lut_baker;

void require(bool condition, const char *message)
{
    if (!condition)
        throw std::runtime_error(message);
}

void check_config()
{
    require(split_config_list(nullptr, 0).empty(), "Missing config has no elements.");
    require(split_config_list("one", 3) == std::vector<std::string>{"one"}, "Respect the supplied length.");
    const char list[] = "\0first,folder\0\0second\0";
    require(split_config_list(list, sizeof(list)) == std::vector<std::string>{"first,folder", "second"},
        "Keep commas and skip empty entries, including the final terminator.");
}

void check_paths(const fs::path &root)
{
    const auto lookup = [](const std::string &key) { return key == "VAR" ? "folder" : ""; };
    for (const auto name : {"folder", "100%", "prefolderpost", "absolute", "literal"})
        fs::create_directory(root / name);
    std::ofstream(root / "file").put('x');
    const auto absolute = (root / "absolute").u8string();
    texture_destination selection;
    selection.refresh(resolve_texture_search_paths({
        "", "missing", "file", ".\\folder\\**", "folder", absolute, "100%%", "%VAR:pre$post%", "%VAR:literal%"
    }, root, lookup));
    const auto &paths = selection.paths;
    require(paths.size() == 5 && selection.chosen == 0, "Skip files, missing folders and duplicates.");
    require(paths[0].directory == root / "folder" && paths[0].entry == ".\\folder\\**" && paths[0].recursive,
        "Preserve the first entry and strip the recursive suffix.");
    require(paths[1].directory == root / "absolute" && !paths[1].recursive, "Accept absolute paths.");
    require(paths[2].directory == root / "100%" && paths[3].directory == root / "prefolderpost" &&
        paths[4].directory == root / "literal", "Expand percent escapes and macro parameters.");
    require(!fs::exists(root / "missing"), "Resolving a search path must never create it.");

    selection.refresh(resolve_texture_search_paths({absolute, "%VAR%", ".\\"}, root, lookup));
    require(selection.chosen == 1 && paths[1].directory == root / "folder" && !paths[1].recursive,
        "Keep the same folder when paths are reordered or spelled differently.");
    require(paths[2].directory == root, "The default search path resolves to the ReShade base.");
    selection.refresh(resolve_texture_search_paths({absolute}, root, lookup));
    require(selection.chosen == 0 && paths.size() == 1, "Fall back to the first folder when the chosen one disappears.");
    selection.refresh({});
    require(paths.empty() && selection.chosen == 0, "An empty list clears the selection.");
}

void check_lookup(const fs::path &root)
{
    const auto first = root / "early";
    const auto chosen = root / "chosen";
    const auto later = root / "late";
    fs::create_directories(first / "one" / "two" / "three");
    fs::create_directory(chosen);
    fs::create_directory(later);
    const auto paths = resolve_texture_search_paths({"early/**", "chosen", "late"}, root);
    std::ofstream(later / "lut.png").put('x');
    const auto clear = describe_texture_load(find_shadowing_texture(paths, 1, "lut.png", 100));
    require(clear.warning.empty() && clear.reload_hint && std::string(clear.reload_hint) ==
        "Set your shader to use this file name, then select Reload on ReShade's Home tab.",
        "Only an export with no earlier match should suggest reloading.");
    const auto nested = first / "one" / "two" / "three" / "lut.png";
    std::ofstream(nested).put('x');
    const auto incomplete = describe_texture_load(find_shadowing_texture(paths, 1, "lut.png", 2));
    require(!incomplete.reload_hint && incomplete.warning ==
        "The LUT was saved. The baker couldn't check all earlier texture search paths. "
        "Look for a file with the same name in those folders before reloading effects.",
        "An incomplete search must warn without suggesting a reload.");
    const auto conflict = describe_texture_load(find_shadowing_texture(paths, 1, "lut.png", 3));
    require(!conflict.reload_hint && conflict.warning ==
        "The LUT was saved, but ReShade will load " + nested.u8string() +
        " instead, because that folder comes first in the texture search paths. "
        "Export under a different name, set that name in your shader and select Reload on the Home tab.",
        "An earlier match must identify the file instead of showing the normal reload hint.");
    const auto direct = resolve_texture_search_paths({"early", "chosen"}, root);
    require(find_shadowing_texture(direct, 1, "lut.png", 100).match.empty(), "Direct searches ignore subdirectories.");
    texture_destination destination;
    destination.refresh(resolve_texture_search_paths({"early", "early/**", "chosen"}, root));
    require(destination.paths.size() == 2 && destination.select(chosen) && destination.search_index() == 2,
        "One visible entry per folder must preserve the original lookup order.");
    require(find_shadowing_texture(destination.searches, destination.search_index(), "lut.png", 100).match == nested,
        "The second entry searches recursively before the selected folder.");
    destination.refresh(resolve_texture_search_paths({"early", "chosen", "early/**"}, root));
    require(destination.search_index() == 1 &&
        find_shadowing_texture(destination.searches, destination.search_index(), "lut.png", 100).match.empty(),
        "A later recursive search cannot take precedence over the selected folder.");
    destination.refresh(resolve_texture_search_paths({"late", "early"}, root));
    require(!destination.select(chosen) && fs::is_directory(chosen), "Reject a removed but still existing directory.");

    auto unavailable = paths;
    unavailable[0].directory = root / "file";
    require(find_shadowing_texture(unavailable, 1, "lut.png", 100).incomplete,
        "A directory that is no longer readable cannot establish file priority.");

    std::ofstream(first / "lut.png").put('x');
    require(find_shadowing_texture(paths, 1, "lut.png", 10).match == first / "lut.png", "Check the root before descendants.");
    require(find_shadowing_texture(direct, 1, "lut.png", 0).match == first / "lut.png", "Direct checks need no walk.");
    const auto overlap = resolve_texture_search_paths({"early/**", "late", "early/one/two/three"}, root);
    fs::remove(first / "lut.png");
    require(find_shadowing_texture(overlap, 2, "lut.png", 100).match.empty(), "An earlier root can find the exported file itself.");
}

void check_writers(const fs::path &root)
{
    export_request request;
    request.directory = root / "temporary";
    fs::create_directory(request.directory);
    request.textures.emplace();
    request.textures->refresh(resolve_texture_search_paths({"temporary"}, root));
    std::string error;
    const auto samples = make_identity_lattice(16, 64, 64);
    quantization_metrics metrics;
    const auto write_cube = [&] {
        return write_cube_atomic(request.directory / "lut.cube", 16, samples, {}, false, error, directory_policy::require_existing);
    };
    const auto write_png = [&] {
        return write_png_lut_atomic(request.directory / "lut.png", 16, samples, png_layout::horizontal, range_policy::reject,
            {}, metrics, error, png_bit_depth::eight, false, directory_policy::require_existing);
    };
    require(write_cube() && write_png(), "Both formats can write to an existing texture folder.");
    const auto unique = make_unique_output_path(request.directory, "lut.png", output_format::png);
    require(unique.filename() == "lut_001.png", "Keep both uses a unique file name.");
    fs::create_directory(root / "other");
    const auto paths = resolve_texture_search_paths({"other", "temporary"}, root);
    std::ofstream(root / "other" / "lut.png").put('x');
    require(find_shadowing_texture(paths, 1, unique.filename(), 100).match.empty(), "The original name cannot shadow a renamed file.");
    std::ofstream(root / "other" / unique.filename()).put('x');
    require(find_shadowing_texture(paths, 1, unique.filename(), 100).match == root / "other" / unique.filename(),
        "Check the actual name written by Keep both.");
    fs::remove_all(request.directory);
    require(!check_export_space(request, error) && error ==
        "The selected texture folder is no longer available. Choose another destination or review Texture search paths in Settings.",
        "Missing folder before the bake.");
    require(!check_export_space(request, error, space_check::before_write) && error ==
        "The selected texture folder is no longer available. No LUT was written. Choose another destination or review Texture search paths in Settings.",
        "Missing folder after the bake.");
    require(!write_cube() && !write_png() && !fs::exists(request.directory), "Neither writer may recreate a missing search path.");
}
}

int main()
{
    const auto root = fs::temp_directory_path() / ("lut_baker_textures_" +
        std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    if (!fs::create_directory(root))
        return 1;
    int result = 0;
    try
    {
        const auto base = fs::canonical(root);
        check_config();
        check_paths(base);
        check_lookup(base);
        check_writers(base);
    }
    catch (const std::exception &error)
    {
        std::cerr << error.what() << '\n';
        result = 1;
    }
    fs::remove_all(root);
    return result;
}
