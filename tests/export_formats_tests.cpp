#include "cube_lut.hpp"
#include "export_settings.hpp"
#include "wilds_tex.hpp"

#include <filesystem>
#include <iostream>
#include <limits>

namespace
{
int failures = 0;
void expect(const bool condition, const char *const label)
{
    if (!condition) { std::cerr << "FAIL: " << label << '\n'; ++failures; }
}
}

int main()
{
    using namespace lut_baker;
    expect(static_cast<int>(output_format::cube) == 0 && static_cast<int>(output_format::rise_tex) == 1 &&
        static_cast<int>(output_format::png) == 2, "existing format identifiers remain unchanged");
    export_preferences preferences;
    expect(preferences.png_depth == png_bit_depth::eight, "PNG defaults to 8 bits per channel");
    std::string error, filename;
    export_request request;
    const auto directory = std::filesystem::temp_directory_path();
    expect(snapshot_export_request(preferences, "default", directory, request, error) && request.format == output_format::cube && request.lattice_size == 64, "default remains CUBE 64");
    for (const std::uint32_t size : { 16u, 32u, 64u, 128u })
    {
        preferences.cube_size = size;
        expect(snapshot_export_request(preferences, "size", directory, request, error) && request.lattice_size == size, "all CUBE presets accepted");
    }
    expect(choose_lattice_layout(16) == std::make_pair(64u, 64u) &&
        choose_lattice_layout(32) == std::make_pair(256u, 128u) &&
        choose_lattice_layout(64) == std::make_pair(512u, 512u) &&
        choose_lattice_layout(128) == std::make_pair(2048u, 1024u), "presets keep their original texture dimensions");
    expect(choose_lattice_layout(33) == std::make_pair(297u, 121u) &&
        choose_lattice_layout(65) == std::make_pair(845u, 325u), "compact exact layouts stay unpadded");
    expect(choose_lattice_layout(67) == std::make_pair(512u, 588u), "67 avoids a 4489-pixel scanline");

    for (auto size = minimum_lut_size; size <= maximum_lut_size; ++size)
    {
        const auto [width, height] = choose_lattice_layout(size);
        const auto count = size * size * size;
        expect(width <= 2048 && height <= 2048 && width * height >= count &&
            width * height - count < width, "only the last row of a bounded texture can have padding");
        if (width * height > count)
            expect((width & (width - 1)) == 0, "padded textures have a power-of-two width");
    }
    for (const int size : { 2, 3, 17, 33, 48, 61, 65, 67, 96, 101, 127, 128 })
    {
        preferences.cube_custom = true;
        preferences.custom_cube_size = size;
        expect(snapshot_export_request(preferences, "custom", directory, request, error) && request.lattice_size == static_cast<std::uint32_t>(size), "custom sizes accepted");
        const auto layout = choose_lattice_layout(request.lattice_size);
        const auto identity = make_identity_lattice(request.lattice_size, layout.first, layout.second);
        const auto count = static_cast<std::uint64_t>(size) * size * size;
        expect(identity.size() == layout.first * layout.second, "identity fills the texture");
        export_estimate budget;
        expect(estimate_export(request, budget, error) && budget.samples == count &&
            budget.float_buffer_bytes == identity.size() * sizeof(float4), "padding only counts toward the texture budget");
        expect(measure_identity_error(identity, request.lattice_size).maximum_absolute <= 3e-8, "custom identity float tolerance");
    }
    const auto saved = request;
    for (const int invalid : { -1, 0, 1, 129, std::numeric_limits<int>::max() })
    {
        preferences.custom_cube_size = invalid;
        expect(!snapshot_export_request(preferences, "invalid", directory, request, error) && request.filename == saved.filename && request.lattice_size == saved.lattice_size, "invalid custom input does not mutate the snapshot");
    }
    expect(choose_lattice_layout(129).first == 0 && make_identity_lattice(129, 1, 1).empty(), "oversized core lattice rejected");
    preferences.custom_cube_size = 65;
    expect(snapshot_export_request(preferences, "saved", directory, request, error), "custom snapshot captured");
    const auto custom_snapshot = request;
    preferences.format = output_format::png;
    preferences.png_size = 32;
    preferences.png_range = range_policy::clamp;
    expect(snapshot_export_request(preferences, "png", directory, request, error) && request.filename == "png.png" && request.range == range_policy::clamp && request.lattice_size == 32, "PNG settings are independent from CUBE");
    const auto png_snapshot = request;
    preferences.png_depth = png_bit_depth::sixteen;
    expect(snapshot_export_request(preferences, "png16", directory, request, error) && request.png_depth == png_bit_depth::sixteen,
        "16-bit PNG preference captured in the export snapshot");
    const auto png16_snapshot = request;
    preferences.png_depth = static_cast<png_bit_depth>(12);
    expect(!snapshot_export_request(preferences, "invalid", directory, request, error) && request.filename == png16_snapshot.filename &&
        request.png_depth == png_bit_depth::sixteen, "invalid PNG bit depth rejected without mutating the active request");
    preferences.png_depth = png_bit_depth::eight;
    expect(snapshot_export_request(preferences, "png", directory, request, error), "switch back to default PNG depth");
    preferences.png_distribution = png_layout::square;
    expect(!snapshot_export_request(preferences, "square", directory, request, error) && request.filename == png_snapshot.filename && request.png_distribution == png_layout::horizontal, "unsupported square size rejected without modifying snapshot");
    preferences.png_size = 64;
    expect(snapshot_export_request(preferences, "square", directory, request, error) && request.png_distribution == png_layout::square, "square 64 accepted");
    preferences.format = output_format::rise_tex;
    preferences.rise_range = range_policy::reject;
    expect(snapshot_export_request(preferences, "rise", directory, request, error) && request.lattice_size == 32 && request.range == range_policy::reject, "Rise size and policy unchanged");
    const auto rise_snapshot = request;
    for (const int invalid : { -1, 4, 99 })
    {
        preferences.format = static_cast<output_format>(invalid);
        expect(!snapshot_export_request(preferences, "invalid", directory, request, error) &&
            request.format == rise_snapshot.format && request.filename == rise_snapshot.filename &&
            request.lattice_size == rise_snapshot.lattice_size, "unsupported format cannot mutate an export snapshot");
    }
    preferences.format = output_format::wilds_tex;
    expect(snapshot_export_request(preferences, "wilds", directory, request, error) && request.lattice_size == 64 &&
        request.filename == "wilds.tex.241106027" && !request.overwrite, "Wilds always bakes at 64 cubed, regardless of CUBE and PNG preferences");
    const auto wilds_snapshot = request;
    preferences.format = output_format::cube;
    expect(snapshot_export_request(preferences, "back", directory, request, error) && request.lattice_size == 65 && request.range == range_policy::reject, "custom CUBE choice preserved across format switches");
    preferences.format = output_format::png;
    expect(snapshot_export_request(preferences, "backpng", directory, request, error) && request.png_depth == png_bit_depth::eight,
        "PNG bit-depth preference survives format switches");
    expect(png_snapshot.png_depth == png_bit_depth::eight && png16_snapshot.png_depth == png_bit_depth::sixteen,
        "changing depth cannot change previously captured exports");
    expect(custom_snapshot.lattice_size == 65 && custom_snapshot.filename == "saved.cube" && png_snapshot.range == range_policy::clamp && png_snapshot.png_distribution == png_layout::horizontal, "active snapshots immutable across preference changes");
    expect(validate_output_filename("lut", filename, error, output_format::png) && filename == "lut.png", "PNG extension added");
    for (const char *name : { ".", "Grade..v2" })
        expect(!validate_output_filename(name, filename, error) &&
            error == "The file name can't be a single dot or contain two dots in a row.", "invalid dot sequence");
    for (const char *name : { "dir/name", "dir\\name", "look?", "a\tb" })
        expect(!validate_output_filename(name, filename, error) &&
            error == "The file name can't include a folder path or any of these characters: < > : \" / \\ | ? *", "invalid Windows file name");
    for (const char *name : { ".cube", ".Look.cube" })
        expect(!validate_output_filename(name, filename, error) &&
            error == "Enter a name before the first dot.", "missing base name");
    expect(!validate_output_filename("con.cube", filename, error) &&
        error == "Windows reserves this file name. Enter a different name.", "reserved Windows device name");
    expect(!validate_output_filename("lut.PNG", filename, error, output_format::png) &&
        error == "End the file name with .png in lowercase. The baker adds it automatically only if the name contains no dots.",
        "wrong case in the extension");
    expect(filename_for_format("lut.png", output_format::png, output_format::cube) == "lut.cube" && filename_for_format("lut.tex.28", output_format::rise_tex, output_format::png) == "lut.png", "all format suffixes switch cleanly");
    const auto formats = { output_format::cube, output_format::png, output_format::rise_tex, output_format::wilds_tex };
    for (const auto format : formats)
    {
        const auto suffix = std::string(output_extension(format));
        expect(validate_output_filename("lut", filename, error, format) && filename == "lut" + suffix,
            "each supported format adds its matching suffix");
        expect(!validate_output_filename("Grade.v2", filename, error, format) &&
            error == "End the file name with " + suffix + " in lowercase. The baker adds it automatically only if the name contains no dots.",
            "a version number needs the format suffix");
        expect(validate_output_filename("Grade.v2" + suffix, filename, error, format), "dotted name with the right suffix");
        for (const auto previous : formats)
        {
            const auto previous_suffix = std::string(output_extension(previous));
            expect(filename_for_format("lut" + previous_suffix, previous, format) == "lut" + suffix,
                "all supported format pairs switch their full suffix");
            if (previous != format)
                expect(!validate_output_filename("lut" + previous_suffix + suffix, filename, error, format) &&
                    error == "Remove " + previous_suffix + " and keep " + suffix + ".",
                    "a filename cannot retain another supported format's suffix");
        }
    }
    for (const auto game_format : { output_format::rise_tex, output_format::wilds_tex })
    {
        const std::string extension = output_extension(game_format);
        for (const auto *name : { "Real Grade-2", "_test", "1.Grade" })
            expect(valid_rehydrated_filename(name + extension, game_format), "Rehydrated accepts supported basenames");
        for (const auto *name : { "!LUT", "grade#", "folder/lut", "folder\\lut", "grade..bak", "grade$",
            "grade<", "grade>", "grade\"", "grade|", "grade?", "grade*", "grade:", "grade\n" })
            expect(!valid_rehydrated_filename(name + extension, game_format), "Rehydrated rejects names it cannot list");
        expect(!valid_rehydrated_filename(extension, game_format), "Rehydrated requires a basename");
    }
    expect(!valid_rehydrated_filename("old.tex.28", output_format::wilds_tex) &&
        !valid_rehydrated_filename("old.tex.241106027", output_format::rise_tex) &&
        !valid_rehydrated_filename("old.cube", output_format::cube), "Rehydrated requires the matching native extension");
    export_estimate estimate;
    expect(estimate_export(wilds_snapshot, estimate, error) && estimate.samples == 262144 &&
        estimate.float_buffer_bytes == 4194304 && estimate.file_bytes == wilds_file_budget,
        "Wilds budgets the actual bake and the smaller native file separately");
    request = wilds_snapshot;
    for (const auto invalid_size : { 2u, 32u, 33u, 63u, 65u, 128u })
    {
        request.lattice_size = invalid_size;
        expect(!estimate_export(request, estimate, error) && estimate.samples == 0 && estimate.file_bytes == 0,
            "Wilds rejects export requests with a size other than 64 before allocating a bake");
    }
    request = custom_snapshot;
    request.format = static_cast<output_format>(99);
    expect(!estimate_export(request, estimate, error) && estimate.samples == 0 && estimate.file_bytes == 0,
        "unsupported format cannot authorize a GPU or file budget");
    request = custom_snapshot;
    request.lattice_size = 128;
    expect(estimate_export(request, estimate, error) && estimate.samples == 2097152 && estimate.float_buffer_bytes == 33554432 && estimate.file_bytes >= 100663296, "128 memory and disk budget");
    const auto insufficient = estimate.file_bytes + 16 * 1024 * 1024 - 1;
    expect(!check_export_capacity(insufficient, estimate, error) && error ==
        "There isn't enough free space for this export and the 16 MiB reserve. Free up space on the drive that contains the output folder.",
        "free-space reserve before baking");
    expect(!check_export_capacity(insufficient, estimate, error, space_check::before_write) && error ==
        "There isn't enough free space for this export and the 16 MiB reserve. No LUT was written. Free up space on the drive that contains the output folder.",
        "free-space reserve after baking");
    expect(check_export_capacity(estimate.file_bytes + 16 * 1024 * 1024, estimate, error), "exact budget and reserve accepted");
    expect(check_export_space(request, error), "existing output volume checked without creating files");
    request.directory = directory / "lut_baker_uncreated_parent" / "child";
    expect(check_export_space(request, error) && !std::filesystem::exists(request.directory), "missing directory checks nearest existing volume without creating it");
    request.format = output_format::png;
    request.png_distribution = png_layout::horizontal;
    expect(estimate_export(request, estimate, error) && estimate.image_width == 16384 && estimate.image_height == 128, "PNG 128 strip dimensions");
    const auto png8_budget = estimate.file_bytes;
    request.png_depth = png_bit_depth::sixteen;
    expect(estimate_export(request, estimate, error) && estimate.file_bytes == png8_budget + estimate.samples * 4 &&
        estimate.float_buffer_bytes == 33554432, "16-bit PNG budget includes larger CPU/file samples without changing the float GPU buffer");
    expect(!check_export_capacity(png8_budget + 16 * 1024 * 1024, estimate, error), "8-bit disk budget cannot authorize a 16-bit export");
    request.png_depth = static_cast<png_bit_depth>(99);
    expect(!estimate_export(request, estimate, error), "invalid bit depth cannot pass the direct capacity check");
    request.png_depth = png_bit_depth::sixteen;
    request.png_distribution = png_layout::square;
    expect(!estimate_export(request, estimate, error), "square 128 cannot silently add padding");
    std::cout << (failures == 0 ? "Export format tests passed\n" : "Export format tests failed\n");
    return failures == 0 ? 0 : 1;
}
