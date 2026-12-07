#include "check_summary.h"

#include "model_limits.h"

#include <algorithm>
#include <sstream>

namespace ayther::minos {

namespace {

int exit_code(CheckTechnicalOutcome outcome) noexcept {
    switch (outcome) {
    case CheckTechnicalOutcome::complete:
        return 0;
    case CheckTechnicalOutcome::incomplete:
        return 2;
    case CheckTechnicalOutcome::invalid_request:
        return 3;
    case CheckTechnicalOutcome::preservation_failure:
        return 4;
    case CheckTechnicalOutcome::divergent:
        return 6;
    }
    return 3;
}

bool valid(const TakeTechnicalResult &result) noexcept {
    return !result.take_id.empty() && result.take_id.size() <= max_identity_bytes &&
           !result.diagnostic_code.empty() && result.diagnostic_code.size() <= max_identity_bytes;
}

std::string_view or_unknown(const std::string &value) noexcept {
    return value.empty() ? std::string_view{"unknown"} : std::string_view{value};
}

} // namespace

std::optional<CheckTechnicalSummary>
summarize_check_results(std::span<const TakeTechnicalResult> results) {
    if (results.empty())
        return std::nullopt;
    const bool is_compare = !results[0].side.empty();
    if (results.size() > (is_compare ? max_request_takes * 2U : max_request_takes))
        return std::nullopt;
    if (is_compare && (results.size() % 2U) != 0U)
        return std::nullopt;
    CheckTechnicalSummary summary;
    summary.takes.assign(results.begin(), results.end());
    for (std::size_t index = 0; index < results.size(); ++index) {
        // Results arrive in request order: position N is the N-th result (RF-1.4),
        // or (position N, side a), (position N, side b) in comparison mode (RF-5.1).
        const std::size_t expected_pos = is_compare ? (index / 2U) : index;
        const std::string_view expected_side = is_compare ? ((index % 2U) == 0U ? "a" : "b") : "";
        if (!valid(results[index]) || results[index].position != expected_pos ||
            results[index].side != expected_side)
            return std::nullopt;
        summary.exit_code = merge_exit_code(summary.exit_code, exit_code(results[index].outcome));
        const auto &take = results[index];
        if (take.traversal == "inspection" || take.traversal == "post_end_inspection")
            ++summary.inspected;
        if (take.playback == "cancelled")
            ++summary.cancelled;
        if (take.playback == "failed" || take.playback == "interrupted")
            ++summary.failed;
        if (take.playback == "not_started")
            ++summary.not_started;
        switch (results[index].outcome) {
        case CheckTechnicalOutcome::complete:
            ++summary.complete;
            break;
        case CheckTechnicalOutcome::incomplete:
            ++summary.incomplete;
            break;
        case CheckTechnicalOutcome::invalid_request:
            ++summary.invalid;
            break;
        case CheckTechnicalOutcome::preservation_failure:
            ++summary.preservation_failure;
            break;
        case CheckTechnicalOutcome::divergent:
            break;
        }
    }
    summary.linear_complete =
        std::all_of(results.begin(), results.end(), [](const TakeTechnicalResult &take) {
            return take.outcome == CheckTechnicalOutcome::complete &&
                   take.playback == "natural_end" && take.traversal == "linear" &&
                   take.evidence == "complete";
        });
    return summary;
}

std::string format_check_summary(const CheckTechnicalSummary &summary) {
    const auto observation = [](const std::optional<bool> value) {
        return value ? (*value ? "true" : "false") : "not_evaluated";
    };
    std::ostringstream output;
    output << "minos_summary: exit_code=" << summary.exit_code << " complete=" << summary.complete
           << " incomplete=" << summary.incomplete << " invalid=" << summary.invalid
           << " preservation_failure=" << summary.preservation_failure
           << " inspected=" << summary.inspected << " cancelled=" << summary.cancelled
           << " failed=" << summary.failed << " not_started=" << summary.not_started
           << " linear_complete=" << (summary.linear_complete ? "true" : "false")
           << " visual_evaluation=not_evaluated";
    for (const auto &take : summary.takes)
        output << "\ntake=" << take.take_id << " position=" << take.position
               << " outcome=" << check_technical_outcome_code(take.outcome)
               << " diagnostic=" << take.diagnostic_code
               << " playback=" << or_unknown(take.playback)
               << " traversal=" << or_unknown(take.traversal)
               << " evidence=" << or_unknown(take.evidence)
               << " audible_restart_observed=" << observation(take.audible_restart_observed)
               << " audible_overlap_observed=" << observation(take.audible_overlap_observed);
    // RF-2.7: a technical natural end says nothing about the visual result.
    output << "\nminos_summary: note=technical_result_is_not_a_visual_evaluation";
    return output.str();
}

std::string_view check_technical_outcome_code(CheckTechnicalOutcome outcome) noexcept {
    switch (outcome) {
    case CheckTechnicalOutcome::complete:
        return "complete";
    case CheckTechnicalOutcome::incomplete:
        return "incomplete";
    case CheckTechnicalOutcome::invalid_request:
        return "invalid_request";
    case CheckTechnicalOutcome::preservation_failure:
        return "preservation_failure";
    case CheckTechnicalOutcome::divergent:
        return "divergent";
    }
    return "invalid_request";
}

int exit_code_priority(int code) noexcept {
    switch (code) {
    case 4:
        return 5;
    case 3:
        return 4;
    case 5:
        return 3;
    case 2:
        return 2;
    case 6:
        return 1;
    case 0:
        return 0;
    default:
        return 4;
    }
}

int merge_exit_code(int current, int candidate) noexcept {
    return exit_code_priority(candidate) > exit_code_priority(current) ? candidate : current;
}

} // namespace ayther::minos
