#pragma once

#include "compare_model.h"
#include "durable_file.h"
#include "execution_identity.h"
#include "fact_model.h"
#include "frame_digest.h"
#include "inspection_fact_builder.h"

#include <array>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace ayther::minos {

enum class AxisOutcome {
    match,
    offset,
    mismatch,
    empty,
    unavailable,
};

enum class Verdict {
    equivalent,
    equivalent_with_offset,
    divergent,
    incomplete,
};

struct AxisResult {
    CompareAxis axis{CompareAxis::inputs};
    bool blocking{};
    AxisOutcome outcome{AxisOutcome::unavailable};
    std::optional<std::uint32_t> first_divergence{};
    std::uint32_t differences{};
    std::uint32_t max_offset{};
    std::vector<std::uint32_t> event_offsets{};

    bool operator==(const AxisResult &) const = default;
};

struct PositionResult {
    std::size_t position{};
    std::string material;
    Verdict verdict{Verdict::incomplete};
    std::optional<std::string> incomplete_reason{};
    std::optional<std::pair<std::string, std::string>> state_selectors{};
    std::array<AxisResult, 5> axes{};
    std::uint8_t empty_blocking{};
    std::vector<std::string> warnings{};

    bool operator==(const PositionResult &) const = default;
};

struct ComparisonReport {
    std::string request_identity;
    std::array<ExecutionIdentity, 2> sides{};
    CompareTolerances tolerances{};
    std::vector<PositionResult> positions{};
    Verdict verdict{Verdict::incomplete};

    bool operator==(const ComparisonReport &) const = default;
};

struct AxisExtractionRule {
    CompareAxis axis{CompareAxis::inputs};
    std::string_view source;
    std::string_view fact_kinds;
    std::string_view key_fields;
};

struct AxisSequenceEvent {
    std::uint32_t frame{};
    std::string key;

    bool operator==(const AxisSequenceEvent &) const = default;
};

struct ExtractedRunAxes {
    std::vector<FrameDigestRecord> digests{};
    bool has_digests{};
    std::vector<AxisSequenceEvent> hd_events{};
    std::vector<AxisSequenceEvent> audio_events{};
    bool fm_seeded{true};
    std::optional<TimelineCompiledRecord> timeline{};
};

[[nodiscard]] std::string_view axis_outcome_code(AxisOutcome outcome) noexcept;
[[nodiscard]] std::optional<AxisOutcome> parse_axis_outcome(std::string_view code) noexcept;
[[nodiscard]] std::string_view verdict_code(Verdict verdict) noexcept;
[[nodiscard]] std::optional<Verdict> parse_verdict(std::string_view code) noexcept;

// MD-514 (RF-5.4, A-8, T-AX-1): rule table and extraction from facts + frame-digests.
[[nodiscard]] std::span<const AxisExtractionRule> axis_extraction_rules() noexcept;
[[nodiscard]] ExtractedRunAxes extract_axes_from_data(std::span<const Fact> facts,
                                                      std::vector<FrameDigestRecord> digests,
                                                      bool has_digests);
[[nodiscard]] std::optional<ExtractedRunAxes>
extract_axes_from_run_dir(const std::filesystem::path &run_dir);

// MD-515 (RF-5.5, A-10): frame-by-frame alignment for inputs, video, game_state.
[[nodiscard]] AxisResult align_frame_axis(CompareAxis axis, bool blocking,
                                          std::span<const FrameDigestRecord> a,
                                          std::span<const FrameDigestRecord> b, bool has_a,
                                          bool has_b);

// MD-516 (RF-5.5, A-10): sequence alignment with offset tolerance for hd and audio.
[[nodiscard]] AxisResult align_sequence_axis(CompareAxis axis, bool blocking,
                                             std::uint32_t tolerance,
                                             std::span<const AxisSequenceEvent> a,
                                             std::span<const AxisSequenceEvent> b);

// MD-517 (RF-5.6, A-11): per-position verdict and request-wide aggregation.
[[nodiscard]] PositionResult evaluate_position_comparison(
    std::size_t position, std::string material, bool execution_incomplete,
    std::optional<std::string> incomplete_reason, const CompareTolerances &tolerances,
    const ExtractedRunAxes &side_a, const ExtractedRunAxes &side_b,
    std::optional<std::pair<std::string, std::string>> state_selectors = std::nullopt);

[[nodiscard]] Verdict
aggregate_comparison_verdict(std::span<const PositionResult> positions) noexcept;

// MD-518 (RNF-5, RNF-3): atomic `minos.comparison 1.0` report persistence and reader.
inline constexpr std::size_t max_comparison_report_bytes = 16U * 1024U * 1024U;

enum class ComparisonReportReadError { missing, unreadable, unsupported_version, invalid };
using ComparisonReportReadResult = std::variant<ComparisonReport, ComparisonReportReadError>;

[[nodiscard]] std::filesystem::path comparison_report_path(const std::filesystem::path &output,
                                                           std::string_view run_id);
[[nodiscard]] std::string format_comparison_report(const ComparisonReport &report);
[[nodiscard]] ComparisonReportReadResult parse_comparison_report(std::string_view text);
[[nodiscard]] ComparisonReportReadResult read_comparison_report(const std::filesystem::path &path);
[[nodiscard]] DurablePublishResult write_comparison_report(const std::filesystem::path &path,
                                                           const ComparisonReport &report,
                                                           DurablePublicationLimits limits = {});

// MD-520 (RF-5.9, plan §4.5, §4.8): `minos_compare` lines and exit codes (0, 6, 2).
[[nodiscard]] std::string format_minos_compare_position(const PositionResult &position);
[[nodiscard]] std::string format_minos_compare_request(const ComparisonReport &report);
[[nodiscard]] int comparison_exit_code(Verdict verdict) noexcept;

} // namespace ayther::minos
