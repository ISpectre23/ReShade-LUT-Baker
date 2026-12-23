#include "wilds_export.hpp"
#include "wilds_tex.hpp"

#include <chrono>
#include <fstream>
#include <iostream>
#include <limits>
#include <stdexcept>

namespace
{
using namespace lut_baker;
namespace fs = std::filesystem;

void require(const bool ok, const std::string &message)
{
    if (!ok)
        throw std::runtime_error(message);
}

wilds_lut::Cube load_cube(const fs::path &path)
{
    std::ifstream input(path, std::ios::binary);
    require(static_cast<bool>(input), "Could not read the CUBE fixture.");
    const std::string text { std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>() };
    return wilds_lut::parse_cube(text);
}

void run_checks(const fs::path &directory)
{
    const auto &neutral = embedded_wilds_data().neutral;
    const auto output = directory / "neutral.tex.241106027";
    std::string error;
    wilds_lut::Bytes decoded;
    wilds_export_progress progress;
    auto invalid_samples = make_identity_lattice(33, 1089, 33);
    require(export_wilds(output, 33, invalid_samples, true, false, progress, error) == wilds_export_status::error &&
        !fs::exists(output), "The size of the native file must not be accepted as the GPU bake size.");
    const auto layout = choose_lattice_layout(wilds_bake_size);
    auto samples = make_identity_lattice(wilds_bake_size, layout.first, layout.second);
    for (auto *channel : { &samples.front().r, &samples.front().g, &samples.front().b,
             &samples.back().r, &samples.back().g, &samples.back().b })
    {
        const float original = *channel;
        for (const float invalid : { std::numeric_limits<float>::quiet_NaN(), std::numeric_limits<float>::infinity(),
                 -std::numeric_limits<float>::infinity() })
        {
            *channel = invalid;
            require(export_wilds(output, wilds_bake_size, samples, true, false, progress, error) == wilds_export_status::error &&
                !fs::exists(output), "Neutral cannot hide invalid GPU samples.");
            require(export_wilds(output, wilds_bake_size, samples, false, false, progress, error) == wilds_export_status::error &&
                error == "The grading produced non-finite values (NaN or infinity). No LUT was written. Bake one technique at a time to see which ones fail." &&
                !fs::exists(output), "Non-finite grading must be rejected before conversion.");
            require(export_wilds(output, wilds_bake_size, samples, false, false, progress, error, false, 1) == wilds_export_status::error &&
                error == "The grading produced non-finite values (NaN or infinity). No LUT was written. Review the selected technique's settings on the Home tab.",
                "Single-technique advice must not suggest separating a chain.");
            *channel = original;
        }
    }
    const auto outcome = export_wilds(output, wilds_bake_size, samples, true, false, progress, error);
    require(outcome == wilds_export_status::success, error);
    require(read_wilds_tex(output, decoded, error) && decoded == neutral, "Empty grading changed CommonHDR.");
    progress.cancel();
    require(progress.stage.load() == wilds_export_stage::publishing, "Publication must win once it starts.");

    require(matches_wilds_lattice(samples, false) && !matches_wilds_lattice(samples, true),
        "Compare only with the precision used for this bake.");
    for (auto &sample : samples)
        for (auto *channel : { &sample.r, &sample.g, &sample.b })
            *channel = half_to_float(float_to_half(*channel));
    require(matches_wilds_lattice(samples, true) && !matches_wilds_lattice(samples, false), "Rounded lattice");
    wilds_export_progress rounded;
    const auto half_output = directory / "half.tex.241106027";
    require(export_wilds(half_output, wilds_bake_size, samples, false, false, rounded, error, true) ==
        wilds_export_status::success && read_wilds_tex(half_output, decoded, error) && decoded == neutral,
        "An unchanged FP16 technique must preserve CommonHDR byte for byte.");
    fs::remove(half_output);
    for (auto *channel : { &samples.back().r, &samples.back().g, &samples.back().b })
    {
        *channel = half_to_float(float_to_half(1.0f) - 1);
        require(!matches_wilds_lattice(samples, true), "Do not discard a one-step half change.");
        *channel = 1.0f;
    }

    wilds_export_progress cancelled;
    cancelled.cancel();
    require(export_wilds(output, {}, true, cancelled, error) == wilds_export_status::cancelled,
        "Cancelled export should not replace a file.");
    require(read_wilds_tex(output, decoded, error) && decoded == neutral, "Cancellation changed the original file.");

    auto changed = neutral;
    changed[264] ^= 0x80; // Exercise preservation of padding on disk.
    require(!write_wilds_tex_atomic(output, changed, true, error, [] { return false; }),
        "Cancelled publication should fail.");
    require(read_wilds_tex(output, decoded, error) && decoded == neutral, "Cancelled publication changed the original file.");
    require(write_wilds_tex_atomic(output, changed, true, error), "Confirmed replacement failed.");
    require(read_wilds_tex(output, decoded, error) && decoded == changed, "Replacement did not preserve the full payload.");
    require(std::distance(fs::directory_iterator(directory), fs::directory_iterator()) == 1, "A temporary file was left behind.");

    const auto &data = embedded_wilds_data();
    wilds_lut::Cube grade { 2, std::vector<wilds_lut::Rgb>(8, { 0.1, 0.2, 0.3 }) };
    const auto interrupted = wilds_lut::convert(grade, data.neutral, data.model, [](const wilds_lut::Progress &update) {
        return update.phase == wilds_lut::Phase::prepare || update.done < 64;
    });
    require(interrupted.status == wilds_lut::Status::cancelled && interrupted.payload.empty(),
        "Interrupting an active conversion returned data.");
}
}

int wmain(int argc, wchar_t **argv)
{
    try
    {
        if (argc == 3 || argc == 4)
        {
            std::string error;
            wilds_export_progress progress;
            const auto cube = load_cube(argv[1]);
            wilds_export_status outcome;
            if (argc == 4 && std::wstring_view(argv[3]) == L"--float-readback")
            {
                std::vector<float4> samples;
                samples.reserve(cube.samples.size());
                for (const auto &rgb : cube.samples)
                    samples.push_back({ static_cast<float>(rgb[0]), static_cast<float>(rgb[1]), static_cast<float>(rgb[2]), 1.0f });
                outcome = export_wilds(argv[2], static_cast<std::uint32_t>(cube.side), samples, false, false, progress, error);
            }
            else
                outcome = export_wilds(argv[2], cube, false, progress, error);
            require(outcome == wilds_export_status::success, error);
            return 0;
        }
        require(argc == 1, "Usage: wilds_export_tests [input.cube output.tex.241106027 [--float-readback]]");
        const auto directory = fs::temp_directory_path() / ("lut_baker_wilds_export_" +
            std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
        require(fs::create_directory(directory), "Could not reserve the test directory.");
        try
        {
            run_checks(directory);
        }
        catch (...)
        {
            std::error_code ignored;
            fs::remove_all(directory, ignored);
            throw;
        }
        fs::remove_all(directory);
        return 0;
    }
    catch (const std::exception &exception)
    {
        std::cerr << exception.what() << '\n';
        return 1;
    }
}
