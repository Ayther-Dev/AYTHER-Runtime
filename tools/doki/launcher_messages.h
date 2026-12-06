#pragma once

#include "doki_types.h"
#include "serve_client.h"

#include <optional>
#include <span>
#include <string>
#include <string_view>

namespace ayther::doki {

// Spec 002 (RNF-7; plan §5.14): the texts of the launcher, Spanish by default.
enum class LauncherLanguage { spanish, english };

enum class LauncherText {
    window_title,
    start,
    cancel,
    remove_pack,
    choose_file,
    add_take,
    remove_take,
    add_timeline,
    remove_timeline,
    move_up,
    move_down,
    repeat_take,
    no_pack,
    no_takes,
    no_timelines,
    summary_title,
    issues_title,
    results_title,
    required_missing,
    // Spec 006 (RF-1.1): neither a take nor a pad timeline was selected.
    required_material_missing,
    phase_idle,
    phase_validating,
    phase_admitted,
    phase_preparing,
    phase_running,
    phase_closing,
    phase_closed,
    current_take,
    playback,
    traversal,
    evidence,
    playback_natural_end,
    playback_cancelled,
    playback_failed,
    playback_interrupted,
    playback_not_started,
    traversal_linear,
    traversal_inspection,
    traversal_post_end_inspection,
    traversal_unknown,
    evidence_complete,
    evidence_incomplete,
    joint_linear_complete,
    joint_not_linear_complete,
    not_a_visual_evaluation,
    validation_unavailable,
    // Spec 012 (RF-5.11): comparison progress, verdicts, axes, and outcomes.
    compare_position,
    compare_side,
    compare_verdict_equivalent,
    compare_verdict_equivalent_with_offset,
    compare_verdict_divergent,
    compare_verdict_incomplete,
    compare_axis_inputs,
    compare_axis_hd,
    compare_axis_audio,
    compare_axis_video,
    compare_axis_game_state,
    compare_outcome_match,
    compare_outcome_offset,
    compare_outcome_mismatch,
    compare_outcome_empty,
    compare_outcome_unavailable,
};

[[nodiscard]] std::span<const LauncherText> all_launcher_texts() noexcept;
[[nodiscard]] std::string_view launcher_text(LauncherLanguage language, LauncherText text) noexcept;
// The label of the field of an option, by its `id` or `launcher_field`, with optional fallback
// to `description_en` from `minos describe` (RF-2.2).
[[nodiscard]] std::string_view field_label(LauncherLanguage language,
                                           std::string_view id_or_field) noexcept;
[[nodiscard]] std::string_view field_label(LauncherLanguage language, std::string_view id_or_field,
                                           std::string_view fallback_description_en) noexcept;
[[nodiscard]] std::string_view section_title(LauncherLanguage language,
                                             OptionCategory category) noexcept;
[[nodiscard]] std::string_view source_text(LauncherLanguage language, ValueSource source) noexcept;
[[nodiscard]] LauncherLanguage parse_launcher_language(std::string_view code) noexcept;
[[nodiscard]] std::optional<std::string> format_serve_error(LauncherLanguage language,
                                                            const ServeHandshakeState &state);

} // namespace ayther::doki
