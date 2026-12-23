#pragma once

#include "cube_lut.hpp"
#include "wilds_lut.hpp"

#include <atomic>

namespace lut_baker
{
enum class wilds_export_stage { preparing, converting, writing, cancelled, publishing };

struct wilds_export_progress
{
    std::atomic<wilds_export_stage> stage { wilds_export_stage::preparing };
    std::atomic<unsigned int> percent { 0 };

    [[nodiscard]] bool advance(wilds_export_stage next) noexcept;
    void cancel() noexcept;
};

struct wilds_conversion_data
{
    wilds_lut::Bytes neutral;
    std::vector<wilds_lut::Rgb> model;
};

// Reads resources from the module that contains the exporter.
const wilds_conversion_data &embedded_wilds_data();

[[nodiscard]] bool matches_wilds_lattice(const std::vector<float4> &samples, bool fp16) noexcept;

enum class wilds_export_status { success, cancelled, error };

wilds_export_status export_wilds(const std::filesystem::path &destination, const wilds_lut::Cube &cube,
    bool overwrite, wilds_export_progress &progress, std::string &error);
wilds_export_status export_wilds(const std::filesystem::path &destination, std::uint32_t bake_size,
    const std::vector<float4> &samples, bool identity, bool overwrite, wilds_export_progress &progress,
    std::string &error, bool fp16 = false, std::size_t technique_count = 0);
}
