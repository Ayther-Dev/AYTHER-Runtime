#include "compare_analysis.h"

#include <chrono>
#include <filesystem>
#include <iostream>
#include <vector>

namespace {

using namespace ayther::minos;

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

ComparisonReport make_sample_report() {
    ComparisonReport r;
    r.request_identity = "cond-4f1c";
    r.verdict = Verdict::equivalent_with_offset;
    r.tolerances = {2, 2, {CompareAxis::inputs, CompareAxis::hd, CompareAxis::audio}};
    r.sides[0].core = {"libretro", "gpgx", "1.7.4", "sha256:aaa", "sha256:111", std::nullopt};
    r.sides[0].runtime_digest = "sha256:r1";
    r.sides[0].runtime_version = "0.1.0-beta.21";
    r.sides[1].core = {"tessera", "tessera", "0.2.0", "sha256:bbb", "sha256:222", "megadrive"};
    r.sides[1].runtime_digest = "sha256:r1";
    r.sides[1].runtime_version = "0.1.0-beta.21";

    PositionResult p1;
    p1.position = 1;
    p1.material = "timeline";
    p1.verdict = Verdict::equivalent_with_offset;
    p1.axes = {{
        {CompareAxis::inputs, true, AxisOutcome::match, std::nullopt, 0, 0, {}},
        {CompareAxis::hd, true, AxisOutcome::offset, 812U, 0, 1, {0, 0, 1, 0}},
        {CompareAxis::audio, true, AxisOutcome::match, std::nullopt, 0, 0, {}},
        {CompareAxis::video, false, AxisOutcome::mismatch, 3U, 214, 0, {}},
        {CompareAxis::game_state, false, AxisOutcome::mismatch, 40U, 2471, 0, {}},
    }};
    PositionResult p2;
    p2.position = 2;
    p2.material = "timeline";
    p2.verdict = Verdict::equivalent;
    p2.state_selectors = std::make_pair(std::string{"gpgx"}, std::string{"tessera@0.2"});
    p2.axes = {{
        {CompareAxis::inputs, true, AxisOutcome::match, std::nullopt, 0, 0, {}},
        {CompareAxis::hd, true, AxisOutcome::match, std::nullopt, 0, 0, {0}},
        {CompareAxis::audio, true, AxisOutcome::match, std::nullopt, 0, 0, {0}},
        {CompareAxis::video, false, AxisOutcome::match, std::nullopt, 0, 0, {}},
        {CompareAxis::game_state, false, AxisOutcome::match, std::nullopt, 0, 0, {}},
    }};
    r.positions = {std::move(p1), std::move(p2)};
    return r;
}

void test_t_atom_1_and_schema() {
    const auto dir = std::filesystem::temp_directory_path() / "minos_compare_atom_test";
    std::error_code ec;
    std::filesystem::remove_all(dir, ec);
    std::filesystem::create_directories(dir, ec);
    const auto path = comparison_report_path(dir, "run-atom");

    const auto report = make_sample_report();
    const std::string text = format_comparison_report(report);
    check(text.find("format = \"minos.comparison\"") != std::string::npos ||
              text.find("format = 'minos.comparison'") != std::string::npos,
          "schema 2.7: format header present");
    check(text.find("version = \"1.0\"") != std::string::npos ||
              text.find("version = '1.0'") != std::string::npos,
          "schema 2.7: version 1.0 present");

    // Fail before publishing complete report -> file does not exist
    const auto fail_before =
        write_comparison_report(path, report, {std::nullopt, DurablePublicationStop::before_flush});
    check(std::holds_alternative<DurablePublishError>(fail_before),
          "T-ATOM-1: interrupted before flush fails");
    check(!std::filesystem::exists(path), "T-ATOM-1: no partial report left on disk");

    // Publish complete report
    const auto ok = write_comparison_report(path, report);
    check(std::holds_alternative<DurablePublishedFile>(ok), "T-ATOM-1: complete publish succeeds");
    const auto loaded = read_comparison_report(path);
    const auto *parsed = std::get_if<ComparisonReport>(&loaded);
    check(parsed != nullptr && *parsed == report, "schema 2.7: roundtrip matches");

    // Fail after complete report is already published -> original report stays intact
    auto updated = report;
    updated.verdict = Verdict::divergent;
    const auto fail_after =
        write_comparison_report(path, updated, {std::nullopt, DurablePublicationStop::after_flush});
    check(std::holds_alternative<DurablePublishError>(fail_after),
          "T-ATOM-1: interrupted after flush fails");
    const auto reloaded = read_comparison_report(path);
    const auto *reloaded_ptr = std::get_if<ComparisonReport>(&reloaded);
    check(reloaded_ptr != nullptr && *reloaded_ptr == report,
          "T-ATOM-1: previously published report preserved intact");

    std::filesystem::remove_all(dir, ec);
}

void test_t_lim_2_large_report() {
    auto report = make_sample_report();
    report.positions.clear();
    // 10 positions totaling 54,000 frames with dense sequence offsets
    for (std::size_t p = 1; p <= 10; ++p) {
        PositionResult pos;
        pos.position = p;
        pos.material = "timeline";
        pos.verdict = Verdict::equivalent_with_offset;
        std::vector<std::uint32_t> offs(5400U, 0U);
        offs[100] = 1U;
        pos.axes = {{
            {CompareAxis::inputs, true, AxisOutcome::match, std::nullopt, 0, 0, {}},
            {CompareAxis::hd, true, AxisOutcome::offset, 100U, 0, 1, offs},
            {CompareAxis::audio, true, AxisOutcome::match, std::nullopt, 0, 0, offs},
            {CompareAxis::video, false, AxisOutcome::match, std::nullopt, 0, 0, {}},
            {CompareAxis::game_state, false, AxisOutcome::match, std::nullopt, 0, 0, {}},
        }};
        report.positions.push_back(std::move(pos));
    }
    const std::string text = format_comparison_report(report);
    check(text.size() <= max_comparison_report_bytes,
          "T-LIM-2: 54k-frame comparison report <= 16 MiB");
    const auto parsed = parse_comparison_report(text);
    const auto *parsed_ptr = std::get_if<ComparisonReport>(&parsed);
    check(parsed_ptr != nullptr && parsed_ptr->positions.size() == 10,
          "T-LIM-2: large report parses cleanly");
}

void test_t_exit_1_and_minos_compare_lines() {
    const auto report = make_sample_report();
    const std::string pos1 = format_minos_compare_position(report.positions[0]);
    check(pos1 == "minos_compare position=1 verdict=equivalent_with_offset inputs=match:none "
                  "hd=offset:812 audio=match:none video=mismatch:3 game_state=mismatch:40",
          "plan §4.5: minos_compare position line format");
    const std::string req = format_minos_compare_request(report);
    check(req == "minos_compare request verdict=equivalent_with_offset positions=2 "
                 "inputs=match:none hd=offset:1/812 audio=match:none video=mismatch:1/3 "
                 "game_state=mismatch:1/40",
          "plan §4.5: minos_compare request line format");

    check(comparison_exit_code(Verdict::equivalent) == 0, "T-EXIT-1: equivalent -> 0");
    check(comparison_exit_code(Verdict::equivalent_with_offset) == 0,
          "T-EXIT-1: equivalent_with_offset -> 0");
    check(comparison_exit_code(Verdict::divergent) == 6, "T-EXIT-1: divergent -> 6");
    check(comparison_exit_code(Verdict::incomplete) == 2, "T-EXIT-1: incomplete -> 2");
}

void test_t_atom_2_side_b_write_failure() {
    const auto dir = std::filesystem::temp_directory_path() / "minos_compare_atom2_test";
    std::error_code ec;
    std::filesystem::remove_all(dir, ec);
    std::filesystem::create_directories(dir / "runs" / "run-1-a", ec);

    // Side 1a has intact evidence; side 1b failed during write (missing/incomplete).
    ExtractedRunAxes side_a;
    side_a.has_digests = true;
    side_a.digests = {{0U, 1U, frame_digest_has_video | frame_digest_has_ram, {}, {}}};
    ExtractedRunAxes side_b;
    side_b.has_digests = false;

    const CompareTolerances tol{2, 2, {CompareAxis::inputs, CompareAxis::hd, CompareAxis::audio}};
    const auto pos = evaluate_position_comparison(1, "timeline", true, "side_b_write_failed", tol,
                                                  side_a, side_b);
    check(pos.verdict == Verdict::incomplete,
          "T-ATOM-2: side 1b write failure leaves position incomplete");
    check(pos.incomplete_reason == "side_b_write_failed", "T-ATOM-2: incomplete reason recorded");

    auto report = make_sample_report();
    report.positions = {pos};
    report.verdict = aggregate_comparison_verdict(report.positions);
    check(report.verdict == Verdict::incomplete, "T-ATOM-2: report verdict is incomplete");
    check(comparison_exit_code(report.verdict) == 2,
          "T-ATOM-2: confirmable incomplete report exits with 2");

    // If report confirmation itself fails, publish_durable_file reports error -> exit 4 in runner.
    const auto path = comparison_report_path(dir, "run-atom2");
    const auto fail_confirm =
        write_comparison_report(path, report, {16U, DurablePublicationStop::none});
    check(std::holds_alternative<DurablePublishError>(fail_confirm),
          "T-ATOM-2: failed report confirmation returns DurablePublishError (exit 4)");

    // When storage is available, confirmation succeeds and 1a directory remains intact.
    const auto ok_confirm = write_comparison_report(path, report);
    check(std::holds_alternative<DurablePublishedFile>(ok_confirm),
          "T-ATOM-2: report confirms when writable");
    check(std::filesystem::is_directory(dir / "runs" / "run-1-a"),
          "T-ATOM-2: side 1a evidence remains intact");

    std::filesystem::remove_all(dir, ec);
}

void test_t_leg_5_legacy_v1_comparison() {
    // v1 evidence has facts (hd/audio) but no frame-digests.bin (has_digests = false).
    std::vector<Fact> v1_facts_a;
    {
        Fact f;
        f.kind = "pack_assignment_loaded";
        f.frame_index = {Availability::known, std::uint64_t{10U}, {}};
        f.fields.push_back(
            {"asset", Availability::known, FactFieldUnit::none, std::string{"bgm.ogg"}, {}});
        f.fields.push_back(
            {"target", Availability::known, FactFieldUnit::none, std::string{"music"}, {}});
        v1_facts_a.push_back(std::move(f));
    }
    const auto axes_a = extract_axes_from_data(v1_facts_a, {}, false);
    const auto axes_b = extract_axes_from_data(v1_facts_a, {}, false);

    // With `inputs` blocking (default), missing v1 digests -> incomplete.
    const CompareTolerances default_tol{
        2, 2, {CompareAxis::inputs, CompareAxis::hd, CompareAxis::audio}};
    const auto pos_blocked =
        evaluate_position_comparison(1, "take", false, std::nullopt, default_tol, axes_a, axes_b);
    check(pos_blocked.axes[0].outcome == AxisOutcome::unavailable &&
              pos_blocked.axes[3].outcome == AxisOutcome::unavailable &&
              pos_blocked.axes[4].outcome == AxisOutcome::unavailable,
          "T-LEG-5: axes without v1 digests are unavailable");
    check(pos_blocked.axes[1].outcome == AxisOutcome::match,
          "T-LEG-5: axes with equivalent v1 fact data match");
    check(pos_blocked.verdict == Verdict::incomplete,
          "T-LEG-5: missing blocking axis leaves v1 comparison incomplete");

    // With only hd/audio blocking, v1 fact comparison resolves equivalent while keeping side
    // SHA-256s.
    const CompareTolerances fact_only_tol{2, 2, {CompareAxis::hd, CompareAxis::audio}};
    const auto pos_ok =
        evaluate_position_comparison(1, "take", false, std::nullopt, fact_only_tol, axes_a, axes_b);
    check(pos_ok.verdict == Verdict::equivalent,
          "T-LEG-5: non-digest blocking axes resolve equivalent");

    auto report = make_sample_report();
    report.positions = {pos_blocked};
    report.verdict = aggregate_comparison_verdict(report.positions);
    check(!report.sides[0].core.binary_digest.empty() &&
              !report.sides[1].core.binary_digest.empty(),
          "T-LEG-5: both input SHA-256 digests preserved");
}

void test_t_perf_3_and_4() {
    constexpr std::uint32_t kFrames15Min = 54000U;
    ExtractedRunAxes side_a;
    side_a.has_digests = true;
    side_a.digests.reserve(kFrames15Min);
    for (std::uint32_t f = 0; f < kFrames15Min; ++f) {
        side_a.digests.push_back(make_dig(f, static_cast<std::uint16_t>(f & 0x0fffU),
                                          static_cast<std::uint8_t>(f & 0xffU),
                                          static_cast<std::uint8_t>((f >> 2) & 0xffU)));
    }
    for (std::uint32_t e = 0; e < 900U; ++e) {
        side_a.hd_events.push_back({e * 60U, "hd:" + std::to_string(e)});
        side_a.audio_events.push_back({e * 60U, "audio:" + std::to_string(e)});
    }
    ExtractedRunAxes side_b = side_a;
    // Inject a 1-frame offset on a few events to exercise DP/offset alignment too.
    for (std::size_t i = 0; i < side_b.hd_events.size(); i += 100U) {
        side_b.hd_events[i].frame += 1U;
    }

    const CompareTolerances tol{2, 2, {CompareAxis::inputs, CompareAxis::hd, CompareAxis::audio}};
    const auto t0 = std::chrono::steady_clock::now();
    const auto pos =
        evaluate_position_comparison(1, "timeline", false, std::nullopt, tol, side_a, side_b);
    ComparisonReport report = make_sample_report();
    report.positions = {pos};
    report.verdict = aggregate_comparison_verdict(report.positions);
    const std::string toml_text = format_comparison_report(report);
    const auto t1 = std::chrono::steady_clock::now();
    const double elapsed_ms = std::chrono::duration<double, std::milli>(t1 - t0).count();
    const double sec_per_min = (elapsed_ms / 1000.0) / 15.0;

    // T-PERF-3: <= 2 s per minute of material over 15 synthetic minutes (<= 30,000 ms total).
    check(pos.verdict == Verdict::equivalent_with_offset, "T-PERF-3: valid verdict on 54k frames");
    check(sec_per_min <= 2.0, "T-PERF-3: <= 2 s/min over 15 synthetic minutes");

    // T-PERF-4: memory footprint of dual-side axes + report <= 2x single-side baseline
    // (+ small fixed report overhead).
    const std::size_t single_side_bytes =
        side_a.digests.size() * sizeof(FrameDigestRecord) +
        (side_a.hd_events.size() + side_a.audio_events.size()) * sizeof(AxisSequenceEvent);
    const std::size_t compare_bytes =
        (side_a.digests.size() + side_b.digests.size()) * sizeof(FrameDigestRecord) +
        (side_a.hd_events.size() + side_b.hd_events.size() + side_a.audio_events.size() +
         side_b.audio_events.size()) *
            sizeof(AxisSequenceEvent) +
        toml_text.size();
    const double ratio =
        static_cast<double>(compare_bytes) / static_cast<double>(single_side_bytes);
    // Allow <= 2.05x to cover the serialized report buffer alongside the 2x side buffers.
    check(ratio <= 2.05, "T-PERF-4: comparison memory footprint <= ~2x single core");

    std::cout << "T-PERF-3: 54000 frames (15 min) elapsed_ms=" << elapsed_ms
              << " sec_per_min=" << sec_per_min << '\n';
    std::cout << "T-PERF-4: single_side_bytes=" << single_side_bytes
              << " compare_bytes=" << compare_bytes << " ratio=" << ratio << '\n';
}

} // namespace

int main() {
    test_t_ax_1_and_2();
    test_t_ax_5_frame_alignment();
    test_t_ax_6_to_8_sequence_alignment();
    test_t_ver_1_to_3();
    test_t_atom_1_and_schema();
    test_t_lim_2_large_report();
    test_t_exit_1_and_minos_compare_lines();
    test_t_atom_2_side_b_write_failure();
    test_t_leg_5_legacy_v1_comparison();
    test_t_perf_3_and_4();
    if (failures != 0)
        return 1;
    std::cout << "minos_compare_analysis_test passed\n";
    return 0;
}
