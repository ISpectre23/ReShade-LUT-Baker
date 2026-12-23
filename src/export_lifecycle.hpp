#pragma once

#include "cube_lut.hpp"
#include "technique_catalog.hpp"

#include <array>
#include <chrono>
#include <cstdlib>
#include <future>
#include <vector>
#include <utility>

namespace lut_baker
{
// The overlay can refresh its selection while the overwrite dialog is open.
struct export_confirmation
{
    export_request request;
    std::string preset;
    std::uint64_t generation = 0;
    std::vector<technique_key> ordered;
    bool preset_changed = false;

    template <typename Catalog>
    [[nodiscard]] bool matches(const Catalog &catalog, const technique_selection &selected,
        const std::string &current_preset, const std::uint64_t current_generation) const
    {
        if (preset_changed || generation != current_generation || preset != current_preset || selected.size() != ordered.size())
            return false;
        std::size_t index = 0;
        for (const auto &entry : catalog)
        {
            if (!selection_contains_exact(selected, entry.key))
                continue;
            if (index >= ordered.size() || !(entry.key == ordered[index]) ||
                entry.key.occurrence_count != ordered[index].occurrence_count)
                return false;
            ++index;
        }
        return index == ordered.size();
    }
};

[[nodiscard]] inline const char *queued_label(const output_format format, const bool identity) noexcept
{
    if (!identity)
        return "Bake queued";
    return format == output_format::wilds_tex ? "Wilds Neutral export queued" : "Identity bake queued";
}

[[nodiscard]] inline const char *exported_label(const output_format format, const bool identity) noexcept
{
    if (!identity)
        return "LUT exported";
    return format == output_format::wilds_tex ? "Wilds Neutral exported and verified" : "Identity LUT exported and verified";
}

[[nodiscard]] inline const char *empty_selection_label(const output_format format) noexcept
{
    return format == output_format::wilds_tex ? "none (Neutral)" : "none (identity)";
}

struct export_result
{
    bool success = false;
    bool warning_incomplete = false;
    bool cancelled = false;
    bool identity = false;
    std::filesystem::path output;
    std::size_t technique_count = 0;
    output_format format = output_format::cube;
    std::uint32_t lattice_size = 0;
    lut_baker::quantization_metrics quantized_metrics;
    png_layout png_distribution = png_layout::horizontal;
    png_bit_depth png_depth = png_bit_depth::eight;
    std::vector<std::string> verified_techniques;
    std::string error;
    std::string warning;
    const char *reload_hint = nullptr;
};

// A diagnostic can fail after the atomic rename. Publication is final.
template <typename Diagnose>
void finish_publication(export_result &result, Diagnose diagnose) noexcept
{
    result.success = true;
    try
    {
        diagnose();
    }
    catch (...)
    {
        result.warning_incomplete = true;
    }
}

template <typename ReadValue>
[[nodiscard]] bool performance_mode_enabled(ReadValue read)
{
    std::string first;
    if (!read(false, first) && !read(true, first))
        return false;
    return std::strtol(first.c_str(), nullptr, 10) != 0 ||
        first == "true" || first == "True" || first == "TRUE";
}

struct export_feedback
{
    std::string warning;
    const char *reload_hint = nullptr;
    std::filesystem::path last_output;
    output_format last_format = output_format::cube;
    std::uint32_t last_lattice_size = 0;
    std::size_t last_technique_count = 0;
    double last_duration_seconds = 0.0;
    error_metrics identity_metrics {};
    bool identity_metrics_valid = false;
    lut_baker::quantization_metrics quantized_metrics;
    bool quantized_metrics_valid = false;
    png_layout last_png_distribution = png_layout::horizontal;
    png_bit_depth last_png_depth = png_bit_depth::eight;

    void reset() { *this = {}; }
};

[[nodiscard]] inline export_result consume_writer(std::future<export_result> writer)
{
    export_result result;
    try
    {
        return writer.get();
    }
    catch (const std::exception &exception)
    {
        result.error = std::string("LUT writer worker failed: ") + exception.what();
    }
    catch (...)
    {
        result.error = "LUT writer worker failed unexpectedly.";
    }
    return result;
}

// A display reset can reuse the same window and swap chain. A new runtime
// in another window must never inherit the old operation's result.
struct display_id
{
    void *window = nullptr;
    std::uint64_t swapchain = 0;

    bool matches(const display_id &other) const noexcept
    {
        return window && window == other.window && swapchain && swapchain == other.swapchain;
    }
};

struct reset_notice
{
    display_id display;
    bool interrupted = false;
    bool recovery_lost = false;
    std::uint64_t operation = 0;
    std::string writer_error;
};

class reset_notices
{
public:
    void remember(reset_notice notice)
    {
        if (!notice.display.window || !notice.display.swapchain)
            return;
        for (auto &entry : notices_)
            if (entry.display.matches(notice.display))
            {
                entry = std::move(notice);
                return;
            }
        notices_[next_] = std::move(notice);
        next_ = (next_ + 1) % notices_.size();
    }

    reset_notice take(display_id display)
    {
        for (auto &entry : notices_)
            if (entry.display.matches(display))
                return std::exchange(entry, reset_notice {});
        return {};
    }

    void report_error(std::uint64_t operation, const std::string &message)
    {
        for (auto &entry : notices_)
            if (entry.operation == operation && operation != 0)
                entry.writer_error = message;
    }

private:
    // A destroyed swap chain may never return. Keep only recent notices.
    std::array<reset_notice, 16> notices_ {};
    std::size_t next_ = 0;
};

struct retired_writer
{
    std::uint64_t operation = 0;
    std::future<export_result> writer;
};

// Transfer ownership before getting the result. Reporting and waiting must
// happen without the lock that protects the runtime list.
class retired_writers
{
public:
    void add(std::uint64_t operation, std::future<export_result> &&writer)
    {
        auto &entry = pending_.emplace_back();
        entry.operation = operation;
        entry.writer = std::move(writer);
    }

    void collect(std::vector<retired_writer> &ready, bool all = false)
    {
        if (all && ready.empty())
        {
            ready.swap(pending_);
            return;
        }
        for (auto it = pending_.begin(); it != pending_.end();)
        {
            if (all || it->writer.wait_for(std::chrono::seconds(0)) == std::future_status::ready)
            {
                ready.push_back(std::move(*it));
                it = pending_.erase(it);
            }
            else
                ++it;
        }
    }

private:
    std::vector<retired_writer> pending_;
};

// A failed presentation may have no matching finish callback. Keep the
// submission pending and allow polling on the next successful frame.
class presentation_schedule
{
public:
    bool begin_present(bool queued, bool submitted, bool writing) noexcept
    {
        if (active_)
            return false;
        just_submitted_ = false;
        if (!queued || submitted || writing)
            return false;
        active_ = true;
        return true;
    }

    bool begin_finish() noexcept
    {
        if (active_ || std::exchange(just_submitted_, false))
            return false;
        active_ = true;
        return true;
    }

    void end(bool submitted_before_present) noexcept
    {
        just_submitted_ = submitted_before_present;
        active_ = false;
    }

private:
    bool active_ = false;
    bool just_submitted_ = false;
};

enum class fence_state { pending, complete, removed };

[[nodiscard]] inline fence_state check_fence(std::uint64_t completed, std::uint64_t target, bool d3d12) noexcept
{
    if (d3d12 && completed == UINT64_MAX)
        return fence_state::removed;
    return completed < target ? fence_state::pending : fence_state::complete;
}

// Construct only after a successful map. Every exit, including a failed
// validation or an exception, must release the staging resource.
template <typename Unmap>
class mapped_region
{
public:
    explicit mapped_region(Unmap unmap) noexcept : unmap_(std::move(unmap)) {}
    mapped_region(const mapped_region &) = delete;
    mapped_region &operator=(const mapped_region &) = delete;
    ~mapped_region() { unmap_(); }

private:
    Unmap unmap_;
};
}
