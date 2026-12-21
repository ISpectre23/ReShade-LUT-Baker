#include "wilds_export.hpp"
#include "wilds_resources.h"
#include "wilds_tex.hpp"

#include <Windows.h>

#include <array>
#include <cmath>
#include <stdexcept>

namespace
{
wilds_lut::Bytes load_resource(HMODULE module, const int id, const std::size_t expected)
{
    const HRSRC resource = FindResourceW(module, MAKEINTRESOURCEW(id), MAKEINTRESOURCEW(10));
    const HGLOBAL loaded = resource != nullptr ? LoadResource(module, resource) : nullptr;
    const auto *const bytes = loaded != nullptr ? static_cast<const std::uint8_t *>(LockResource(loaded)) : nullptr;
    if (bytes == nullptr || SizeofResource(module, resource) != expected)
        throw std::runtime_error("Wilds conversion data is missing or incomplete. Install a fresh copy of the add-on.");
    return { bytes, bytes + expected };
}
}

namespace lut_baker
{
bool wilds_export_progress::advance(const wilds_export_stage next) noexcept
{
    auto current = stage.load();
    while (current != wilds_export_stage::cancelled && current != wilds_export_stage::publishing)
    {
        if (stage.compare_exchange_weak(current, next))
            return true;
    }
    return false;
}

void wilds_export_progress::cancel() noexcept
{
    (void)advance(wilds_export_stage::cancelled);
}

const wilds_conversion_data &embedded_wilds_data()
{
    static const wilds_conversion_data data = [] {
        static const wchar_t module_anchor = 0;
        HMODULE module = nullptr;
        if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
            &module_anchor, &module))
            throw std::runtime_error("Could not locate the add-on's Wilds conversion data.");
        constexpr auto model_bytes = wilds_lut::model_side * wilds_lut::model_side * wilds_lut::model_side * 3 * sizeof(double);
        return wilds_conversion_data {
            load_resource(module, WILDS_NEUTRAL_RESOURCE, wilds_lut::payload_size),
            wilds_lut::read_model(load_resource(module, WILDS_MODEL_RESOURCE, model_bytes))
        };
    }();
    return data;
}

wilds_export_status export_wilds(const std::filesystem::path &destination, const wilds_lut::Cube &cube,
    const bool overwrite, wilds_export_progress &progress, std::string &error)
{
    try
    {
        if (progress.stage.load() == wilds_export_stage::cancelled)
            return wilds_export_status::cancelled;
        const auto &data = embedded_wilds_data();
        const auto converted = wilds_lut::convert(cube, data.neutral, data.model, [&progress](const wilds_lut::Progress &update) {
            const bool preparing = update.phase == wilds_lut::Phase::prepare;
            if (!progress.advance(preparing ? wilds_export_stage::preparing : wilds_export_stage::converting))
                return false;
            if (update.total != 0)
            {
                const std::size_t scaled = update.done * (preparing ? 5 : 90) / update.total;
                progress.percent.store(static_cast<unsigned int>(scaled + (preparing ? 0 : 5)));
            }
            return true;
        });
        if (converted.status == wilds_lut::Status::cancelled || !progress.advance(wilds_export_stage::writing))
            return wilds_export_status::cancelled;
        progress.percent.store(96);
        // Cancellation and publication compete for the same state so a
        // cancelled export cannot replace an existing file.
        if (write_wilds_tex_atomic(destination, converted.payload, overwrite, error, [&progress] {
            return progress.advance(wilds_export_stage::publishing);
        }))
            return wilds_export_status::success;
    }
    catch (const std::invalid_argument &exception)
    {
        error = std::string("Wilds conversion rejected the baked data. No LUT was written. ") + exception.what() +
            " Check the selected grading techniques and try again.";
    }
    return progress.stage.load() == wilds_export_stage::cancelled ? wilds_export_status::cancelled : wilds_export_status::error;
}

// Compare against the actual upload. Rounding to half is not a grade,
// but even a single representable step away from that input can be one.
bool matches_wilds_lattice(const std::vector<float4> &samples, const bool fp16) noexcept
{
    constexpr auto side = wilds_bake_size;
    if (samples.size() != side * side * side)
        return false;
    std::array<float, side> axis {};
    for (std::size_t i = 0; i < side; ++i)
    {
        const float value = static_cast<float>(i) / (side - 1);
        axis[i] = fp16 ? half_to_float(float_to_half(value)) : value;
    }
    for (std::size_t i = 0; i < samples.size(); ++i)
    {
        const auto &rgb = samples[i];
        if (rgb.r != axis[i % side] || rgb.g != axis[i / side % side] || rgb.b != axis[i / (side * side)])
            return false;
    }
    return true;
}

wilds_export_status export_wilds(const std::filesystem::path &destination, const std::uint32_t bake_size,
    const std::vector<float4> &samples, const bool identity, const bool overwrite,
    wilds_export_progress &progress, std::string &error, const bool fp16)
{
    if (bake_size != wilds_bake_size || samples.size() != static_cast<std::size_t>(wilds_bake_size) * wilds_bake_size * wilds_bake_size)
    {
        error = "The Wilds bake did not produce the required 64x64x64 color grid. No LUT was written. Try the bake again.";
        return wilds_export_status::error;
    }
    if (!identity && matches_wilds_lattice(samples, fp16))
        return export_wilds(destination, wilds_lut::Cube {}, overwrite, progress, error);

    wilds_lut::Cube cube;
    if (!identity)
    {
        cube.side = static_cast<int>(bake_size);
        cube.samples.reserve(samples.size());
    }
    for (std::size_t i = 0; i < samples.size(); ++i)
    {
        if ((i % 4096) == 0 && progress.stage.load() == wilds_export_stage::cancelled)
            return wilds_export_status::cancelled;
        const auto &sample = samples[i];
        if (!std::isfinite(sample.r) || !std::isfinite(sample.g) || !std::isfinite(sample.b))
        {
            error = "The grading produced invalid colors (NaN or infinity). No LUT was written. Check the selected grading techniques and try again.";
            return wilds_export_status::error;
        }
        if (!identity)
            cube.samples.push_back({ sample.r, sample.g, sample.b });
    }
    return export_wilds(destination, cube, overwrite, progress, error);
}
}
