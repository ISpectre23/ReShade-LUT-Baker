#include "export_lifecycle.hpp"

#include <iostream>
#include <stdexcept>

namespace
{
using namespace lut_baker;

void require(bool ok, const char *message)
{
    if (!ok)
        throw std::runtime_error(message);
}

void confirmation_checks()
{
    struct entry { technique_key key; };
    const technique_key a { "A.fx", "A" }, b { "B.fx", "B" }, duplicate { "A.fx", "A", 0, 2 };
    const std::vector<entry> both { { a }, { b } }, remaining { { b } }, reversed { { b }, { a } };
    const std::vector<entry> loading, ambiguous { { duplicate } };
    export_confirmation dialog { {}, "P.ini", 4, { a } };
    for (bool replace : { false, true })
    {
        dialog.request.overwrite = replace;
        require(dialog.matches(both, { a }, "P.ini", 4), "unchanged selection");
        require(!dialog.matches(remaining, {}, "P.ini", 4), "grading must not become identity");
        require(!dialog.matches(loading, { a }, "P.ini", 4), "unavailable catalog");
        require(!dialog.matches(both, { a }, "Q.ini", 4), "changed preset");
        dialog.preset_changed = true;
        require(!dialog.matches(both, { a }, "P.ini", 4), "preset changed and switched back");
        dialog.preset_changed = false;
        require(!dialog.matches(both, { a }, "P.ini", 5), "reload with identical names");
        require(!dialog.matches(ambiguous, { duplicate }, "P.ini", 4), "new duplicate");
        require(!dialog.matches(ambiguous, { a }, "P.ini", 4), "stale duplicate count");
        dialog.ordered = { a, b };
        require(!dialog.matches(remaining, { b }, "P.ini", 4), "partial selection");
        require(!dialog.matches(reversed, { a, b }, "P.ini", 4), "changed order");
        dialog.ordered.clear();
        require(dialog.matches(loading, {}, "P.ini", 4), "requested identity");
        dialog.ordered = { a };
    }
}

void configuration_checks()
{
    for (const auto format : { output_format::cube, output_format::png, output_format::rise_tex, output_format::wilds_tex })
    {
        const bool wilds = format == output_format::wilds_tex;
        require(std::string(queued_label(format, true)) == (wilds ? "Wilds Neutral export queued" : "Identity bake queued"),
            "empty selection queue label");
        require(std::string(exported_label(format, true)) == (wilds ? "Wilds Neutral exported and verified" : "Identity LUT exported and verified"),
            "empty selection result label");
        require(std::string(empty_selection_label(format)) == (wilds ? "none (Neutral)" : "none (identity)"),
            "empty technique count");
        require(std::string(queued_label(format, false)) == "Bake queued" &&
            std::string(exported_label(format, false)) == "LUT exported", "grading labels do not depend on format");
    }

    const auto enabled = [](std::string local, std::string global) {
        return performance_mode_enabled([&](bool fallback, std::string &value) {
            value = fallback ? global : local;
            return !value.empty();
        });
    };
    for (const auto *value : { "1", "true", "True", "TRUE", "-2", "+1" })
        require(enabled(value, "") && enabled("", value), "local and global true values");
    require(!enabled("0", "1") && !enabled("false", "true") && !enabled("", ""), "local setting takes priority");
}

void writer_checks()
{
    export_result published;
    finish_publication(published, [] { throw std::runtime_error("diagnostic failed"); });
    require(published.success && published.warning_incomplete && published.error.empty(), "publication is final");

    retired_writers pending;
    std::vector<retired_writer> ready;
    for (auto format : { output_format::cube, output_format::png, output_format::rise_tex, output_format::wilds_tex })
        for (const bool success : { true, false })
        {
            std::promise<export_result> completion;
            pending.add(1, completion.get_future());
            pending.collect(ready);
            require(ready.empty(), "reset cannot wait for the writer");
            export_result result;
            result.format = format;
            result.success = success;
            result.error = success ? "" : "no disk";
            completion.set_value(result);
            pending.collect(ready);
            pending.collect(ready);
            require(ready.size() == 1, "consume each writer once");
            const auto outcome = consume_writer(std::move(ready.front().writer));
            require(outcome.format == format && outcome.success == success && outcome.error == result.error,
                "preserve writer outcome across a reset");
            ready.clear();
        }
    std::promise<export_result> cancelled;
    pending.add(3, cancelled.get_future());
    export_result stopped;
    stopped.cancelled = true;
    cancelled.set_value(stopped);
    pending.collect(ready);
    require(ready.size() == 1 && consume_writer(std::move(ready.front().writer)).cancelled,
        "a cancelled conversion is not a failed publication");
    ready.clear();

    std::promise<export_result> running;
    pending.add(2, running.get_future());
    pending.collect(ready, true);
    require(ready.size() == 1, "shutdown takes ownership even without another presentation");
    running.set_value({});
    (void)consume_writer(std::move(ready.front().writer));
    ready.clear();
    pending.collect(ready, true);
    require(ready.empty(), "shutdown left a writer in the module");
    std::promise<export_result> failed;
    failed.set_exception(std::make_exception_ptr(std::runtime_error("write error")));
    require(consume_writer(failed.get_future()).error.find("write error") != std::string::npos, "lost worker exception");
}

void reset_checks()
{
    reset_notices notices;
    int a = 0, b = 0;
    const display_id first { &a, 1 }, second { &b, 2 };
    notices.remember({ first, false, true, 10, {} });
    notices.remember({ second, true, false, 11, {} });
    require(notices.take({ &a, 2 }).operation == 0, "unrelated swap chain");
    require(notices.take({ &b, 1 }).operation == 0, "unrelated window");
    require(notices.take(second).interrupted, "interrupted bake in second window");
    require(notices.take(first).recovery_lost, "recovery interrupted after cancellation");
    require(!notices.take(first).recovery_lost, "deliver notice once");
    notices.remember({ first, false, false, 12, {} });
    notices.report_error(10, "old error");
    require(notices.take(first).writer_error.empty(), "late error must not replace a newer result");
    notices.remember({ first, false, false, 13, {} });
    notices.report_error(13, "no disk");
    require(notices.take(first).writer_error == "no disk", "missing writer error");
    export_feedback feedback;
    feedback.warning = "previous";
    feedback.reload_hint = "previous";
    feedback.last_output = "previous.png";
    feedback.quantized_metrics_valid = feedback.identity_metrics_valid = true;
    feedback.reset();
    require(feedback.warning.empty() && !feedback.reload_hint && feedback.last_output.empty() && !feedback.quantized_metrics_valid &&
        !feedback.identity_metrics_valid, "stale details after rejection");
}

void presentation_checks()
{
    presentation_schedule frames;
    require(!frames.begin_present(false, false, false), "idle");
    require(frames.begin_present(true, false, false), "submit inside presentation");
    require(!frames.begin_present(true, false, false), "reentrant submission");
    require(!frames.begin_finish(), "reentrant poll");
    frames.end(true);
    require(!frames.begin_finish(), "no poll during the submission frame");
    require(!frames.begin_present(true, true, false), "duplicate submission");
    require(frames.begin_finish(), "poll on later frame");
    frames.end(false);
    require(frames.begin_present(true, false, false), "retry after reload");
    frames.end(true);
    require(!frames.begin_present(true, true, false), "missing finish must not trigger resubmission");
    require(frames.begin_finish(), "drain cancelled work after failed presentation");
    frames.end(false);
    require(!frames.begin_present(true, false, true), "writer runs outside the queue lock");
    require(frames.begin_finish(), "normal finish path");
    frames.end(false);
}

void readback_checks()
{
    require(check_fence(1, 2, true) == fence_state::pending && check_fence(2, 2, true) == fence_state::complete &&
        check_fence(3, 2, true) == fence_state::complete, "fence completion");
    require(check_fence(UINT64_MAX, 2, true) == fence_state::removed &&
        check_fence(UINT64_MAX, 2, false) == fence_state::complete, "device removal is specific to D3D12");
    int calls = 0;
    try
    {
        mapped_region region([&] { ++calls; });
        throw std::bad_alloc();
    }
    catch (const std::bad_alloc &) {}
    require(calls == 1, "unmap on exception");
}
}

int main()
{
    try
    {
        confirmation_checks();
        configuration_checks();
        writer_checks();
        reset_checks();
        presentation_checks();
        readback_checks();
        return 0;
    }
    catch (const std::exception &error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
