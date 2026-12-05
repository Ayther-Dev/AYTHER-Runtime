#pragma once

#include "fact_model.h"

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace ayther::minos {

// Spec 002, contracts.md C2 (RF-2.13, RF-5.8): the `inspection_event` fact class. The
// supervisor reads it with read_inspection_event; the Runtime builds it with the builder.
struct InspectionEvent {
    // Order of the visit, from 1.
    std::uint64_t seq{};
    // pause|resume|step_forward|step_back|recover_failed|overlay_toggle|interrupted|recovered|
    // advance_take
    std::string control;
    std::uint64_t frame_before{};
    std::uint64_t frame_after{};
    std::uint64_t visit{};
    // In the time of the take.
    std::uint64_t elapsed_ms{};
    bool operator==(const InspectionEvent &) const = default;
};

// The inspection facts have their own producer, `inspection`, with its own sequence.
inline constexpr std::string_view inspection_producer = "inspection";

[[nodiscard]] Fact make_inspection_event_fact(std::string run_id, std::uint64_t producer_sequence,
                                              const InspectionEvent &event);

// C2 (RF-7.4, RF-7.5, RF-7.7): the record of one visit to one frame. An empty reason means the
// frame was composable; a measure is written only when it is known.
struct RenderFrameRecord {
    std::uint64_t frame{};
    std::uint64_t visit{};
    std::string not_composable_reason;
    std::uint64_t occurrences{};
    std::optional<double> processing_ms;
    std::optional<double> fps_instant;
};

[[nodiscard]] Fact make_render_frame_fact(std::string run_id, std::uint64_t producer_sequence,
                                          const RenderFrameRecord &record);

// Spec 002, DI-15 (evidence 1.2): the Engine facts a recovery produced silently are not evidence
// (plan D14); each recovery declares, per producer, the interval of sequences it excluded and
// why. The audit takes a declared gap as an exclusion, never as a loss; an undeclared gap is
// still a loss.
inline constexpr std::string_view silent_recovery_cause = "silent_recovery";

struct FactExclusion {
    // Order of the recovery in the run, from 1.
    std::uint64_t recovery{};
    // The Engine producer, as in the fact ids (`engine-<n>`).
    std::string producer;
    // The excluded sequences, both ends included.
    std::uint64_t sequence_from{};
    std::uint64_t sequence_to{};
    std::string cause{silent_recovery_cause};
    bool operator==(const FactExclusion &) const = default;
};

[[nodiscard]] Fact make_fact_exclusion_fact(std::string run_id, std::uint64_t producer_sequence,
                                            const FactExclusion &exclusion);

// Spec 006 (RF-4.2): how the pad timeline of this run was compiled: the timing of the core,
// the frames it produced, where it started and whether a register shadow was next to its
// bookmark. `fm_seeded` says if that shadow reached the detector.
struct TimelineCompiledRecord {
    double fps{};
    std::uint64_t frames{};
    std::uint64_t steps{};
    // power_on | state
    std::string start;
    // `state-<sha256>` of the restored bookmark; empty for power_on.
    std::string state_id;
    // present | absent | not_applicable
    std::string fm_sidecar;
    bool fm_seeded{};
    // Spec 012 (RF-4.12): normalized selector (or "any"), state family, and executed core identity.
    std::string state_selector;
    std::string state_family;
    std::string core_identity;
    bool operator==(const TimelineCompiledRecord &) const = default;
};

[[nodiscard]] Fact make_timeline_compiled_fact(std::string run_id, std::uint64_t producer_sequence,
                                               const TimelineCompiledRecord &record);
[[nodiscard]] std::optional<TimelineCompiledRecord> read_timeline_compiled(const Fact &fact);
// A `fact_exclusion` with every field, a recovery from 1, an `engine-` producer, a
// non-empty interval from 1 and the cause `silent_recovery`; anything else is not one.
[[nodiscard]] std::optional<FactExclusion> read_fact_exclusion(const Fact &fact);

} // namespace ayther::minos
