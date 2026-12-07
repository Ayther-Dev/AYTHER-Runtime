#pragma once

#include "doki_types.h"
#include "environment_resolver.h"
#include "launcher_messages.h"

#include <cstddef>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace ayther::doki {

// Spec 002, plan §5.14 (RF-1, RF-2): the pure model of the launcher form. One field per
// option of the table; it builds the ReplayRequest, keeps the result of the preflight per
// field, knows the phase and the take in progress, and enables Start and Cancel.
struct ModelField {
    OptionDescriptor descriptor;
    std::string value;
    // Repeatable options: takes and core options, in order.
    std::vector<std::string> values;
};

struct SummaryLine {
    std::string key;
    std::string value;
    ValueSource source{ValueSource::explicit_option};
    // RF-1.3: the pack value `none` is shown as «Sin pack».
    bool no_pack{};
};

struct TakeResultRow {
    std::size_t position{};
    // The take or the pad timeline (`kind`) of the slot.
    std::string take;
    MaterialKind kind{MaterialKind::take};
    LauncherText playback{LauncherText::playback_not_started};
    LauncherText traversal{LauncherText::traversal_unknown};
    LauncherText evidence{LauncherText::evidence_incomplete};
    std::vector<std::string> reasons;
    std::string diagnostic;
};

struct CompareAxisProgress {
    std::string axis;
    std::string outcome;
    std::string first_divergence;
};

struct ComparePositionProgress {
    std::size_t position{};
    std::string verdict;
    std::vector<CompareAxisProgress> axes;
};

struct CompareProgress {
    std::size_t current_position{};
    std::string current_side;
    std::string request_verdict;
    std::vector<ComparePositionProgress> positions;
};

// D-10 (RF-1.6): a path pasted between one pair of double quotes (Windows "Copy as path") is
// the path without them; anything else is kept as typed. Every path field goes through it, so
// the effective value shown and the one recorded are the path itself.
[[nodiscard]] std::string unquoted_path(std::string value);

using Preflighter = std::function<PreflightResult(const DokiRequest &)>;

class LauncherModel;

// DI-23 (RF-1.1, RF-1.6): applies `--flag=value` lines, one field each, as explicit values.
// Takes and core options repeat in order. Empty lines are ignored. An unknown flag or a line
// without `--flag=` rejects the whole text: the result lists each such line and nothing is
// applied.
[[nodiscard]] std::vector<std::string> apply_prefill(LauncherModel &model, std::string_view text);

class LauncherModel final {
  public:
    LauncherModel() = default;
    explicit LauncherModel(std::vector<OptionDescriptor> descriptors);

    void set_descriptors(std::vector<OptionDescriptor> descriptors);
    [[nodiscard]] std::vector<OptionDescriptor> descriptors() const;
    [[nodiscard]] const std::vector<ModelField> &fields() const noexcept { return fields_; }
    [[nodiscard]] std::string value(std::string_view flag) const;
    void set(std::string_view flag, std::string value);
    void remove_pack();

    // RF-1.4: ordered takes with explicit repetitions.
    [[nodiscard]] const std::vector<std::string> &takes() const;
    void add_take(std::string path);
    void remove_take(std::size_t position);
    void move_take(std::size_t from, std::size_t to);
    void repeat_take(std::size_t position);
    // Spec 006 (RF-5): the same list operations for any repeatable path option, such as the
    // pad timelines (`--timeline`).
    [[nodiscard]] const std::vector<std::string> &values(std::string_view flag) const;
    void add_value(std::string_view flag, std::string path);
    void remove_value(std::string_view flag, std::size_t position);
    void move_value(std::string_view flag, std::size_t from, std::size_t to);
    void repeat_value(std::string_view flag, std::size_t position);
    [[nodiscard]] const std::vector<std::string> &timelines() const { return values("--timeline"); }
    void add_timeline(std::string path) { add_value("--timeline", std::move(path)); }
    void set_values(std::string_view flag, std::vector<std::string> values);

    // RF-1.6: the environment fills what the user did not select.
    void set_environment(EnvironmentValues environment);
    [[nodiscard]] std::optional<std::string> environment_issue(std::string_view flag) const;

    [[nodiscard]] DokiRequest request() const;
    [[nodiscard]] std::vector<FieldIssue> missing_required() const;

    // RF-1.7, RF-2.2: any change requires a new preflight before starting.
    void revalidate(const Preflighter &preflight);
    bool apply_validation_result(std::uint64_t token, std::uint64_t current_token,
                                 PreflightResult result);
    void set_validation_unavailable(bool unavailable) noexcept;
    [[nodiscard]] bool validation_unavailable() const noexcept { return validation_unavailable_; }
    void set_serve_launch_allowed(bool allowed) noexcept;
    [[nodiscard]] bool serve_launch_allowed() const noexcept { return serve_launch_allowed_; }
    [[nodiscard]] bool needs_validation() const noexcept { return dirty_; }
    [[nodiscard]] std::uint64_t edit_generation() const noexcept { return edit_generation_; }
    [[nodiscard]] const std::vector<FieldIssue> &issues() const noexcept { return issues_; }
    [[nodiscard]] std::optional<std::string> issue_of(std::string_view flag) const;
    [[nodiscard]] std::optional<std::string> take_issue(std::size_t position) const;
    // The issue of the value at `position` of a repeatable option: `--flag[position]`.
    [[nodiscard]] std::optional<std::string> value_issue(std::string_view flag,
                                                         std::size_t position) const;
    // Spec 006 (RF-2.3): the diagnostic lines of the last preflight.
    [[nodiscard]] const std::vector<std::string> &diagnostics() const noexcept {
        return diagnostics_;
    }
    [[nodiscard]] std::vector<SummaryLine> summary() const;
    [[nodiscard]] std::optional<ValueSource> source_of(std::string_view key) const;

    [[nodiscard]] bool can_start() const;
    [[nodiscard]] bool start_enabled() const { return can_start(); }
    [[nodiscard]] bool cancel_enabled() const noexcept { return active_; }

    // RF-2.3: phases of the request in progress.
    void on_started();
    void on_phase(RequestPhase phase);
    void on_report_line(std::string_view line);
    void on_finished(const RequestOutcome &outcome);
    [[nodiscard]] bool active() const noexcept { return active_; }
    [[nodiscard]] RequestPhase phase() const noexcept { return phase_; }
    [[nodiscard]] std::optional<std::size_t> current_take() const noexcept { return current_take_; }

    // RF-2.4, RF-2.12: the results of the last request.
    [[nodiscard]] const std::vector<TakeResultRow> &results() const noexcept { return results_; }
    [[nodiscard]] std::optional<LauncherText> joint_result() const noexcept { return joint_; }
    [[nodiscard]] const std::vector<FieldIssue> &run_issues() const noexcept { return run_issues_; }
    [[nodiscard]] const std::optional<CompareProgress> &compare_progress() const noexcept {
        return compare_;
    }

  private:
    void mark_dirty() noexcept {
        dirty_ = true;
        ++edit_generation_;
    }

    [[nodiscard]] ModelField *find(std::string_view flag);
    [[nodiscard]] const ModelField *find(std::string_view flag) const;
    [[nodiscard]] bool from_environment(std::string_view key) const;

    std::vector<ModelField> fields_;
    EnvironmentValues environment_;
    std::vector<EffectiveValue> effective_;
    std::vector<FieldIssue> issues_;
    std::vector<std::string> diagnostics_;
    bool dirty_{true};
    std::uint64_t edit_generation_{1};
    bool validation_unavailable_{};
    bool serve_launch_allowed_{true};
    bool active_{};
    RequestPhase phase_{};
    std::optional<std::size_t> current_take_;
    std::vector<TakeResultRow> results_;
    std::optional<LauncherText> joint_;
    std::vector<FieldIssue> run_issues_;
    std::optional<CompareProgress> compare_;
};

} // namespace ayther::doki
