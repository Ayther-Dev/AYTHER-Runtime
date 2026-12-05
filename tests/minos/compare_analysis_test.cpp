#include "compare_analysis.h"

#include <iostream>
#include <vector>

namespace {

int failures = 0;

void check(bool cond, const char *msg) {
    if (!cond) {
        std::cerr << "FAIL: " << msg << '\n';
        ++failures;
    }
}

ayther::minos::FrameDigestRecord
make_dig(std::uint32_t frame, std::uint16_t mask, std::uint8_t vid_byte, std::uint8_t ram_byte,
         std::uint8_t presence = ayther::minos::frame_digest_has_video |
                                 ayther::minos::frame_digest_has_ram) {
    ayther::minos::FrameDigestRecord r;
    r.frame = frame;
    r.inputs_mask = mask;
    r.presence = presence;
    r.video_sha256.fill(vid_byte);
    r.ram_sha256.fill(ram_byte);
    return r;
}

void test_t_ax_1_and_2() {
    const auto rules = ayther::minos::axis_extraction_rules();
    check(rules.size() == 5U, "T-AX-1: 5 axis extraction rules");

    std::vector<ayther::minos::Fact> facts;
    ayther::minos::Fact hd_fact;
    hd_fact.kind = "pack_assignment_loaded";
    hd_fact.frame_index = {ayther::minos::Availability::known, 10U, {}};
    hd_fact.fields.push_back({"asset",
                              ayther::minos::Availability::known,
                              ayther::minos::FactFieldUnit::none,
                              std::string{"bg.png"},
                              {}});
    hd_fact.fields.push_back({"target",
                              ayther::minos::Availability::known,
                              ayther::minos::FactFieldUnit::none,
                              std::string{"plane_a"},
                              {}});
    facts.push_back(hd_fact);

    ayther::minos::Fact au_fact;
    au_fact.kind = "hd_playback_decision";
    au_fact.frame_index = {ayther::minos::Availability::known, 12U, {}};
    au_fact.fields.push_back({"action",
                              ayther::minos::Availability::known,
                              ayther::minos::FactFieldUnit::none,
                              std::string{"start"},
                              {}});
    au_fact.fields.push_back({"resource",
                              ayther::minos::Availability::known,
                              ayther::minos::FactFieldUnit::none,
                              std::string{"sfx_jump"},
                              {}});
    au_fact.fields.push_back({"voice",
                              ayther::minos::Availability::known,
                              ayther::minos::FactFieldUnit::none,
                              std::string{"0"},
                              {}});
    facts.push_back(au_fact);

    const auto extracted = ayther::minos::extract_axes_from_data(facts, {}, false);
    check(extracted.hd_events.size() == 1U && extracted.hd_events[0].frame == 10U,
          "T-AX-2: hd event extracted");
    check(extracted.audio_events.size() == 1U && extracted.audio_events[0].frame == 12U,
          "T-AX-2: audio event extracted");
}

void test_t_ax_5_frame_alignment() {
    using namespace ayther::minos;
    const std::vector<FrameDigestRecord> a{make_dig(0, 1, 0x10, 0x20), make_dig(1, 2, 0x11, 0x21)};
    const std::vector<FrameDigestRecord> b_same = a;
    const std::vector<FrameDigestRecord> b_diff{make_dig(0, 1, 0x10, 0x20),
                                                make_dig(1, 3, 0x11, 0x21)};
    const std::vector<FrameDigestRecord> b_short{make_dig(0, 1, 0x10, 0x20)};

    const auto m = align_frame_axis(CompareAxis::inputs, true, a, b_same, true, true);
    check(m.outcome == AxisOutcome::match && m.differences == 0U && !m.first_divergence,
          "T-AX-5: frame match");

    const auto d = align_frame_axis(CompareAxis::inputs, true, a, b_diff, true, true);
    check(d.outcome == AxisOutcome::mismatch && d.differences == 1U && d.first_divergence == 1U,
          "T-AX-5: frame mismatch");

    const auto l = align_frame_axis(CompareAxis::video, false, a, b_short, true, true);
    check(l.outcome == AxisOutcome::mismatch && l.differences == 1U && l.first_divergence == 1U,
          "T-AX-5: length mismatch");

    const auto u = align_frame_axis(CompareAxis::video, false, a, b_same, false, true);
    check(u.outcome == AxisOutcome::unavailable, "T-AX-5: unavailable");
}

void test_t_ax_6_to_8_sequence_alignment() {
    using namespace ayther::minos;
    const std::vector<AxisSequenceEvent> a{{10, "k1"}, {20, "k2"}};
    const std::vector<AxisSequenceEvent> b_off{{10, "k1"}, {22, "k2"}};
    const std::vector<AxisSequenceEvent> b_grow{{10, "k1"}, {24, "k2"}};
    const std::vector<AxisSequenceEvent> b_key{{10, "k1"}, {20, "k3"}};
    const std::vector<AxisSequenceEvent> b_extra{{10, "k1"}, {20, "k2"}, {30, "k3"}};

    const auto off = align_sequence_axis(CompareAxis::hd, true, 2U, a, b_off);
    check(off.outcome == AxisOutcome::offset && off.max_offset == 2U &&
              off.event_offsets == std::vector<std::uint32_t>({0U, 2U}),
          "T-AX-6: offset within tolerance");

    const auto mis_tol = align_sequence_axis(CompareAxis::hd, true, 2U, a, b_grow);
    check(mis_tol.outcome == AxisOutcome::mismatch && mis_tol.first_divergence == 20U &&
              mis_tol.max_offset == 4U,
          "T-AX-7: exceeding tolerance becomes mismatch");

    const auto mis_key = align_sequence_axis(CompareAxis::audio, true, 2U, a, b_key);
    check(mis_key.outcome == AxisOutcome::mismatch && mis_key.first_divergence == 20U,
          "T-AX-8: different key");

    const auto mis_extra = align_sequence_axis(CompareAxis::audio, true, 2U, a, b_extra);
    check(mis_extra.outcome == AxisOutcome::mismatch && mis_extra.first_divergence == 30U,
          "T-AX-8: extra event");

    const auto emp = align_sequence_axis(CompareAxis::hd, true, 2U, {}, {});
    check(emp.outcome == AxisOutcome::empty, "T-AX-8: empty");
}

void test_t_ver_1_to_3() {
    using namespace ayther::minos;
    CompareTolerances tol;
    ExtractedRunAxes a;
    a.has_digests = true;
    a.digests = {make_dig(0, 1, 0x10, 0x20)};
    ExtractedRunAxes b = a;

    // Vacuous (inputs match, hd/audio empty)
    const auto vac = evaluate_position_comparison(0, "take", false, std::nullopt, tol, a, b);
    check(vac.verdict == Verdict::equivalent && vac.empty_blocking == 2U &&
              vac.warnings == std::vector<std::string>({"compare_vacuous"}),
          "T-VER-2: compare_vacuous");

    // Asymmetric FM seed -> incomplete
    b.fm_seeded = false;
    const auto fm_inc = evaluate_position_comparison(0, "timeline", false, std::nullopt, tol, a, b);
    check(fm_inc.verdict == Verdict::incomplete &&
              fm_inc.incomplete_reason == std::optional<std::string>{"compare_fm_seed_asymmetric"},
          "T-VER-3: asymmetric fm_seeded -> incomplete");
    b.fm_seeded = true;

    // Non-blocking video mismatch stays equivalent
    b.digests[0].video_sha256[0] ^= 0xffU;
    a.hd_events = {{1, "k"}};
    b.hd_events = {{2, "k"}};
    const auto eq_off = evaluate_position_comparison(1, "timeline", false, std::nullopt, tol, a, b);
    check(eq_off.verdict == Verdict::equivalent_with_offset,
          "T-VER-1: informative video mismatch does not fail blocking equivalent_with_offset");

    // Aggregation: worst verdict wins
    const std::vector<PositionResult> all{vac, eq_off, fm_inc};
    check(aggregate_comparison_verdict(all) == Verdict::incomplete,
          "T-VER-1: aggregate worst verdict");
}

} // namespace

int main() {
    test_t_ax_1_and_2();
    test_t_ax_5_frame_alignment();
    test_t_ax_6_to_8_sequence_alignment();
    test_t_ver_1_to_3();
    if (failures != 0)
        return 1;
    std::cout << "minos_compare_analysis_test passed\n";
    return 0;
}
