#include "compare_analysis.h"

#include "fact_fragment_store.h"
#include "long_path.h"

#include <toml++/toml.hpp>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <sstream>
#include <system_error>

namespace ayther::minos {
namespace {

constexpr std::array<AxisExtractionRule, 5> kRules{{
    {CompareAxis::inputs, "frame-digests", "frame_digest", "frame,inputs_mask"},
    {CompareAxis::hd, "facts",
     "pack_assignment_loaded|assignment_selection|hd_tile_substitution|hd_sprite_substitution",
     "kind,element,target"},
    {CompareAxis::audio, "facts", "sequence_candidate_decision|hd_playback_decision|hd_voice_end",
     "kind,sequence_or_resource,voice"},
    {CompareAxis::video, "frame-digests", "frame_digest", "frame,video_sha256"},
    {CompareAxis::game_state, "frame-digests", "frame_digest", "frame,ram_sha256"},
}};

[[nodiscard]] std::string field_text(const Fact &fact, std::string_view name) {
    for (const auto &f : fact.fields) {
        if (f.name != name || f.availability != Availability::known)
            continue;
        if (const auto *s = std::get_if<std::string>(&f.value))
            return *s;
        if (const auto *u = std::get_if<std::uint64_t>(&f.value))
            return std::to_string(*u);
        if (const auto *i = std::get_if<std::int64_t>(&f.value))
            return std::to_string(*i);
        if (const auto *b = std::get_if<bool>(&f.value))
            return *b ? "true" : "false";
    }
    return {};
}

[[nodiscard]] std::uint32_t fact_frame(const Fact &fact) noexcept {
    if (fact.frame_index.availability == Availability::known && fact.frame_index.value.has_value())
        return static_cast<std::uint32_t>(*fact.frame_index.value);
    return 0U;
}

[[nodiscard]] bool is_blocking_axis(const CompareTolerances &tolerances,
                                    CompareAxis axis) noexcept {
    return std::find(tolerances.blocking.begin(), tolerances.blocking.end(), axis) !=
           tolerances.blocking.end();
}

} // namespace

std::string_view axis_outcome_code(AxisOutcome outcome) noexcept {
    switch (outcome) {
    case AxisOutcome::match:
        return "match";
    case AxisOutcome::offset:
        return "offset";
    case AxisOutcome::mismatch:
        return "mismatch";
    case AxisOutcome::empty:
        return "empty";
    case AxisOutcome::unavailable:
        return "unavailable";
    }
    return "unavailable";
}

std::optional<AxisOutcome> parse_axis_outcome(std::string_view code) noexcept {
    if (code == "match")
        return AxisOutcome::match;
    if (code == "offset")
        return AxisOutcome::offset;
    if (code == "mismatch")
        return AxisOutcome::mismatch;
    if (code == "empty")
        return AxisOutcome::empty;
    if (code == "unavailable")
        return AxisOutcome::unavailable;
    return std::nullopt;
}

std::string_view verdict_code(Verdict verdict) noexcept {
    switch (verdict) {
    case Verdict::equivalent:
        return "equivalent";
    case Verdict::equivalent_with_offset:
        return "equivalent_with_offset";
    case Verdict::divergent:
        return "divergent";
    case Verdict::incomplete:
        return "incomplete";
    }
    return "incomplete";
}

std::optional<Verdict> parse_verdict(std::string_view code) noexcept {
    if (code == "equivalent")
        return Verdict::equivalent;
    if (code == "equivalent_with_offset")
        return Verdict::equivalent_with_offset;
    if (code == "divergent")
        return Verdict::divergent;
    if (code == "incomplete")
        return Verdict::incomplete;
    return std::nullopt;
}

std::span<const AxisExtractionRule> axis_extraction_rules() noexcept { return kRules; }

std::string join_colon(std::string_view a, std::string_view b, std::string_view c,
                       std::string_view d = {}) {
    std::string out;
    out.reserve(a.size() + b.size() + c.size() + d.size() + 3U);
    out.append(a);
    out.push_back(':');
    out.append(b);
    out.push_back(':');
    out.append(c);
    if (!d.empty()) {
        out.push_back(':');
        out.append(d);
    }
    return out;
}

ExtractedRunAxes extract_axes_from_data(std::span<const Fact> facts,
                                        std::vector<FrameDigestRecord> digests, bool has_digests) {
    ExtractedRunAxes out;
    out.digests = std::move(digests);
    out.has_digests = has_digests;

    for (const auto &fact : facts) {
        if (fact.kind == "timeline_compiled") {
            if (auto tl = read_timeline_compiled(fact)) {
                if (tl->start == "state")
                    out.fm_seeded = tl->fm_seeded;
                out.timeline = std::move(tl);
            }
            continue;
        }
        if (fact.kind == "pack_assignment_loaded") {
            auto elem = field_text(fact, "asset");
            if (elem.empty())
                elem = field_text(fact, "signature");
            auto target = field_text(fact, "target");
            if (target.empty())
                target = field_text(fact, "bus");
            out.hd_events.push_back({fact_frame(fact), join_colon(fact.kind, elem, target)});
        } else if (fact.kind == "assignment_selection") {
            if (field_text(fact, "result") == "selected") {
                const auto elem = field_text(fact, "selected_signature");
                const auto target = field_text(fact, "branch");
                out.hd_events.push_back({fact_frame(fact), join_colon(fact.kind, elem, target)});
            }
        } else if (fact.kind == "hd_tile_substitution" || fact.kind == "hd_sprite_substitution") {
            auto elem = field_text(fact, "element");
            if (elem.empty())
                elem = field_text(fact, "asset");
            auto target = field_text(fact, "target");
            if (target.empty())
                target = field_text(fact, "slot");
            out.hd_events.push_back({fact_frame(fact), join_colon(fact.kind, elem, target)});
        } else if (fact.kind == "sequence_candidate_decision") {
            auto dec = field_text(fact, "decision");
            if (dec.empty())
                dec = field_text(fact, "result");
            if (dec == "selected") {
                auto seq = field_text(fact, "sequence");
                if (seq.empty())
                    seq = field_text(fact, "resource");
                const auto voice = field_text(fact, "voice");
                out.audio_events.push_back({fact_frame(fact), join_colon(fact.kind, seq, voice)});
            }
        } else if (fact.kind == "hd_playback_decision") {
            const auto action = field_text(fact, "action");
            if (action == "start" || action == "replace" || action == "maintain" ||
                action == "restart") {
                auto res = field_text(fact, "resource");
                if (res.empty())
                    res = field_text(fact, "key");
                if (res.empty() && fact.assignment_id.value)
                    res = *fact.assignment_id.value;
                auto voice = field_text(fact, "voice");
                if (voice.empty())
                    voice = field_text(fact, "occurrence");
                out.audio_events.push_back(
                    {fact_frame(fact), join_colon(fact.kind, action, res, voice)});
            }
        } else if (fact.kind == "hd_voice_end") {
            auto res = field_text(fact, "key");
            if (res.empty())
                res = field_text(fact, "resource");
            auto voice = field_text(fact, "voice");
            if (voice.empty())
                voice = field_text(fact, "occurrence");
            out.audio_events.push_back({fact_frame(fact), join_colon(fact.kind, res, voice)});
        }
    }
    return out;
}

std::optional<ExtractedRunAxes> extract_axes_from_run_dir(const std::filesystem::path &run_dir) {
    std::error_code ec;
    if (!std::filesystem::is_directory(run_dir, ec))
        return std::nullopt;

    std::vector<Fact> all_facts;
    const auto facts_dir = run_dir / "facts";
    if (std::filesystem::is_directory(facts_dir, ec)) {
        std::vector<std::filesystem::path> fragment_paths;
        for (const auto &entry : std::filesystem::directory_iterator(facts_dir, ec)) {
            if (entry.is_regular_file() && entry.path().extension() == ".aqf4")
                fragment_paths.push_back(entry.path());
        }
        std::sort(fragment_paths.begin(), fragment_paths.end());
        for (const auto &fp : fragment_paths) {
            const auto loaded = read_fact_fragment(fp);
            if (const auto *frag = std::get_if<StoredFactFragment>(&loaded)) {
                all_facts.insert(all_facts.end(), frag->facts.begin(), frag->facts.end());
            } else {
                return std::nullopt;
            }
        }
    }

    const auto digests_path = frame_digests_stream_path(run_dir);
    std::vector<FrameDigestRecord> digests;
    bool has_digests = false;
    if (std::filesystem::is_regular_file(digests_path, ec)) {
        auto read_dig = read_frame_digest_stream(digests_path);
        if (!read_dig)
            return std::nullopt;
        digests = std::move(*read_dig);
        has_digests = true;
    }
    return extract_axes_from_data(all_facts, std::move(digests), has_digests);
}

AxisResult align_frame_axis(CompareAxis axis, bool blocking, std::span<const FrameDigestRecord> a,
                            std::span<const FrameDigestRecord> b, bool has_a, bool has_b) {
    AxisResult res;
    res.axis = axis;
    res.blocking = blocking;
    if (!has_a || !has_b || a.empty() || b.empty()) {
        res.outcome = AxisOutcome::unavailable;
        return res;
    }

    if (axis == CompareAxis::video || axis == CompareAxis::game_state) {
        const std::uint8_t bit =
            axis == CompareAxis::video ? frame_digest_has_video : frame_digest_has_ram;
        const bool a_ok = std::all_of(a.begin(), a.end(), [bit](const FrameDigestRecord &r) {
            return (r.presence & bit) != 0U;
        });
        const bool b_ok = std::all_of(b.begin(), b.end(), [bit](const FrameDigestRecord &r) {
            return (r.presence & bit) != 0U;
        });
        if (!a_ok || !b_ok) {
            res.outcome = AxisOutcome::unavailable;
            return res;
        }
    }

    const std::size_t n = std::min(a.size(), b.size());
    std::uint32_t diffs{};
    std::optional<std::uint32_t> first_div;
    for (std::size_t i = 0; i < n; ++i) {
        bool eq = true;
        if (axis == CompareAxis::inputs)
            eq = (a[i].inputs_mask == b[i].inputs_mask);
        else if (axis == CompareAxis::video)
            eq = (a[i].video_sha256 == b[i].video_sha256);
        else if (axis == CompareAxis::game_state)
            eq = (a[i].ram_sha256 == b[i].ram_sha256);
        if (!eq) {
            ++diffs;
            if (!first_div.has_value())
                first_div = static_cast<std::uint32_t>(i);
        }
    }
    const std::size_t len_diff =
        a.size() > b.size() ? (a.size() - b.size()) : (b.size() - a.size());
    diffs += static_cast<std::uint32_t>(len_diff);
    if (len_diff > 0U && !first_div.has_value())
        first_div = static_cast<std::uint32_t>(n);

    res.differences = diffs;
    res.first_divergence = first_div;
    res.outcome = (diffs == 0U) ? AxisOutcome::match : AxisOutcome::mismatch;
    return res;
}

AxisResult align_sequence_axis(CompareAxis axis, bool blocking, std::uint32_t tolerance,
                               std::span<const AxisSequenceEvent> a,
                               std::span<const AxisSequenceEvent> b) {
    AxisResult res;
    res.axis = axis;
    res.blocking = blocking;
    if (a.empty() && b.empty()) {
        res.outcome = AxisOutcome::empty;
        return res;
    }

    const std::size_t n = std::min(a.size(), b.size());
    if (a.size() != b.size()) {
        std::uint32_t key_diffs = 0U;
        std::optional<std::uint32_t> first_div;
        for (std::size_t i = 0; i < n; ++i) {
            if (a[i].key != b[i].key) {
                ++key_diffs;
                if (!first_div.has_value())
                    first_div = a[i].frame;
            }
        }
        const std::size_t extra =
            a.size() > b.size() ? (a.size() - b.size()) : (b.size() - a.size());
        if (!first_div.has_value())
            first_div = a.size() > n ? a[n].frame : b[n].frame;
        res.outcome = AxisOutcome::mismatch;
        res.differences = key_diffs + static_cast<std::uint32_t>(extra);
        res.first_divergence = first_div;
        return res;
    }

    res.event_offsets.reserve(n);
    std::uint32_t key_diffs = 0U;
    std::optional<std::uint32_t> first_key_div;
    std::uint32_t tol_diffs = 0U;
    std::optional<std::uint32_t> first_tol_div;
    std::optional<std::uint32_t> first_offset_frame;
    std::uint32_t max_off = 0U;
    for (std::size_t i = 0; i < n; ++i) {
        const auto fa = static_cast<std::int64_t>(a[i].frame);
        const auto fb = static_cast<std::int64_t>(b[i].frame);
        const auto off = static_cast<std::uint32_t>(std::abs(fa - fb));
        res.event_offsets.push_back(off);
        max_off = std::max(max_off, off);
        if (off > 0U && !first_offset_frame.has_value())
            first_offset_frame = std::min(a[i].frame, b[i].frame);
        if (a[i].key != b[i].key) {
            ++key_diffs;
            if (!first_key_div.has_value())
                first_key_div = a[i].frame;
        }
        if (off > tolerance) {
            ++tol_diffs;
            if (!first_tol_div.has_value())
                first_tol_div = std::min(a[i].frame, b[i].frame);
        }
    }
    res.max_offset = max_off;
    if (key_diffs > 0U) {
        res.outcome = AxisOutcome::mismatch;
        res.differences = key_diffs;
        res.first_divergence = first_key_div;
        return res;
    }
    if (max_off == 0U) {
        res.outcome = AxisOutcome::match;
        return res;
    }
    if (max_off <= tolerance) {
        res.outcome = AxisOutcome::offset;
        res.first_divergence = first_offset_frame;
        return res;
    }
    res.outcome = AxisOutcome::mismatch;
    res.differences = tol_diffs;
    res.first_divergence = first_tol_div;
    return res;
}

PositionResult
evaluate_position_comparison(std::size_t position, std::string material, bool execution_incomplete,
                             std::optional<std::string> incomplete_reason,
                             const CompareTolerances &tolerances, const ExtractedRunAxes &side_a,
                             const ExtractedRunAxes &side_b,
                             std::optional<std::pair<std::string, std::string>> state_selectors) {
    PositionResult pos;
    pos.position = position;
    pos.material = std::move(material);
    pos.state_selectors = std::move(state_selectors);

    pos.axes[0] =
        align_frame_axis(CompareAxis::inputs, is_blocking_axis(tolerances, CompareAxis::inputs),
                         side_a.digests, side_b.digests, side_a.has_digests, side_b.has_digests);
    pos.axes[1] =
        align_sequence_axis(CompareAxis::hd, is_blocking_axis(tolerances, CompareAxis::hd),
                            tolerances.hd_max_offset, side_a.hd_events, side_b.hd_events);
    pos.axes[2] =
        align_sequence_axis(CompareAxis::audio, is_blocking_axis(tolerances, CompareAxis::audio),
                            tolerances.audio_max_offset, side_a.audio_events, side_b.audio_events);
    pos.axes[3] =
        align_frame_axis(CompareAxis::video, is_blocking_axis(tolerances, CompareAxis::video),
                         side_a.digests, side_b.digests, side_a.has_digests, side_b.has_digests);
    pos.axes[4] = align_frame_axis(
        CompareAxis::game_state, is_blocking_axis(tolerances, CompareAxis::game_state),
        side_a.digests, side_b.digests, side_a.has_digests, side_b.has_digests);

    if (execution_incomplete) {
        pos.verdict = Verdict::incomplete;
        pos.incomplete_reason = std::move(incomplete_reason);
        return pos;
    }
    if (side_a.fm_seeded != side_b.fm_seeded) {
        pos.verdict = Verdict::incomplete;
        pos.incomplete_reason = "compare_fm_seed_asymmetric";
        return pos;
    }

    bool any_unavailable_blocking = false;
    bool any_mismatch_blocking = false;
    bool any_offset_blocking = false;
    bool any_non_input_blocking = false;
    bool all_non_input_blocking_empty = true;

    for (const auto &ax : pos.axes) {
        if (!ax.blocking)
            continue;
        if (ax.outcome == AxisOutcome::empty)
            ++pos.empty_blocking;
        if (ax.outcome == AxisOutcome::unavailable)
            any_unavailable_blocking = true;
        else if (ax.outcome == AxisOutcome::mismatch)
            any_mismatch_blocking = true;
        else if (ax.outcome == AxisOutcome::offset)
            any_offset_blocking = true;

        if (ax.axis != CompareAxis::inputs) {
            any_non_input_blocking = true;
            if (ax.outcome != AxisOutcome::empty)
                all_non_input_blocking_empty = false;
        }
    }

    if (any_unavailable_blocking) {
        pos.verdict = Verdict::incomplete;
        pos.incomplete_reason = "blocking_axis_unavailable";
    } else if (any_mismatch_blocking) {
        pos.verdict = Verdict::divergent;
    } else if (any_offset_blocking) {
        pos.verdict = Verdict::equivalent_with_offset;
    } else {
        pos.verdict = Verdict::equivalent;
    }

    if (any_non_input_blocking && all_non_input_blocking_empty) {
        pos.warnings.emplace_back("compare_vacuous");
    }
    return pos;
}

Verdict aggregate_comparison_verdict(std::span<const PositionResult> positions) noexcept {
    if (positions.empty())
        return Verdict::incomplete;
    auto rank = [](Verdict v) noexcept -> int {
        switch (v) {
        case Verdict::equivalent:
            return 0;
        case Verdict::equivalent_with_offset:
            return 1;
        case Verdict::divergent:
            return 2;
        case Verdict::incomplete:
            return 3;
        }
        return 3;
    };
    Verdict worst = Verdict::equivalent;
    for (const auto &p : positions) {
        if (rank(p.verdict) > rank(worst))
            worst = p.verdict;
    }
    return worst;
}

std::filesystem::path comparison_report_path(const std::filesystem::path &output,
                                             std::string_view run_id) {
    return output / "requests" / run_id / "comparison-report.toml";
}

std::string format_comparison_report(const ComparisonReport &report) {
    toml::table root;
    root.insert("format", "minos.comparison");
    root.insert("version", "1.0");
    root.insert("request_identity", report.request_identity);
    root.insert("verdict", std::string{verdict_code(report.verdict)});

    toml::table tolerances;
    tolerances.insert("hd_max_offset", static_cast<std::int64_t>(report.tolerances.hd_max_offset));
    tolerances.insert("audio_max_offset",
                      static_cast<std::int64_t>(report.tolerances.audio_max_offset));
    toml::array blocking_arr;
    for (const auto axis : report.tolerances.blocking)
        blocking_arr.push_back(std::string{compare_axis_code(axis)});
    tolerances.insert("blocking", std::move(blocking_arr));
    root.insert("tolerances", std::move(tolerances));

    toml::array sides_arr;
    constexpr std::array<std::string_view, 2> kLabels{"a", "b"};
    for (std::size_t i = 0; i < 2; ++i) {
        const auto &side = report.sides[i];
        toml::table st;
        st.insert("label", std::string{kLabels[i]});
        st.insert("provider", side.core.provider);
        st.insert("family", side.core.family);
        st.insert("declared_version", side.core.declared_version);
        if (side.core.backend_id && !side.core.backend_id->empty())
            st.insert("backend_id", *side.core.backend_id);
        st.insert("binary_digest", side.core.binary_digest);
        st.insert("config_digest", side.core.config_digest);
        st.insert("runtime_digest", side.runtime_digest);
        st.insert("runtime_version", side.runtime_version);
        sides_arr.push_back(std::move(st));
    }
    root.insert("sides", std::move(sides_arr));

    toml::array positions_arr;
    for (const auto &pos : report.positions) {
        toml::table pt;
        pt.insert("position", static_cast<std::int64_t>(pos.position));
        pt.insert("material", pos.material);
        pt.insert("verdict", std::string{verdict_code(pos.verdict)});
        if (pos.incomplete_reason && !pos.incomplete_reason->empty())
            pt.insert("incomplete_reason", *pos.incomplete_reason);
        if (pos.state_selectors) {
            toml::table sel;
            sel.is_inline(true);
            sel.insert("a", pos.state_selectors->first);
            sel.insert("b", pos.state_selectors->second);
            pt.insert("state_selectors", std::move(sel));
        }
        pt.insert("empty_blocking", static_cast<std::int64_t>(pos.empty_blocking));
        toml::array warn_arr;
        for (const auto &w : pos.warnings)
            warn_arr.push_back(w);
        pt.insert("warnings", std::move(warn_arr));

        toml::array axes_arr;
        for (const auto &ax : pos.axes) {
            toml::table at;
            at.is_inline(true);
            at.insert("axis", std::string{compare_axis_code(ax.axis)});
            at.insert("blocking", ax.blocking);
            at.insert("outcome", std::string{axis_outcome_code(ax.outcome)});
            if (ax.first_divergence)
                at.insert("first_divergence", static_cast<std::int64_t>(*ax.first_divergence));
            else
                at.insert("first_divergence", "none");
            at.insert("differences", static_cast<std::int64_t>(ax.differences));
            at.insert("max_offset", static_cast<std::int64_t>(ax.max_offset));
            if (!ax.event_offsets.empty()) {
                toml::array offs;
                for (const auto o : ax.event_offsets)
                    offs.push_back(static_cast<std::int64_t>(o));
                at.insert("event_offsets", std::move(offs));
            }
            axes_arr.push_back(std::move(at));
        }
        pt.insert("axes", std::move(axes_arr));
        positions_arr.push_back(std::move(pt));
    }
    root.insert("positions", std::move(positions_arr));

    std::ostringstream out;
    out << root << '\n';
    return out.str();
}

ComparisonReportReadResult parse_comparison_report(std::string_view text) {
    try {
        const auto doc = toml::parse(text);
        const auto format = doc["format"].value<std::string>();
        const auto version = doc["version"].value<std::string>();
        if (!format || *format != "minos.comparison" || !version)
            return ComparisonReportReadError::invalid;
        if (*version != "1.0")
            return ComparisonReportReadError::unsupported_version;

        const auto req_id = doc["request_identity"].value<std::string>();
        const auto verdict_str = doc["verdict"].value<std::string>();
        const auto verdict = verdict_str ? parse_verdict(*verdict_str) : std::nullopt;
        if (!req_id || !verdict)
            return ComparisonReportReadError::invalid;

        ComparisonReport report;
        report.request_identity = *req_id;
        report.verdict = *verdict;

        const auto *tol = doc["tolerances"].as_table();
        if (tol == nullptr)
            return ComparisonReportReadError::invalid;
        const auto hd_off = (*tol)["hd_max_offset"].value<std::int64_t>();
        const auto audio_off = (*tol)["audio_max_offset"].value<std::int64_t>();
        const auto *blocking_arr = (*tol)["blocking"].as_array();
        if (!hd_off || *hd_off < 0 || !audio_off || *audio_off < 0 || blocking_arr == nullptr)
            return ComparisonReportReadError::invalid;
        report.tolerances.hd_max_offset = static_cast<std::uint32_t>(*hd_off);
        report.tolerances.audio_max_offset = static_cast<std::uint32_t>(*audio_off);
        report.tolerances.blocking.clear();
        for (const auto &node : *blocking_arr) {
            const auto s = node.value<std::string>();
            const auto ax = s ? parse_compare_axis(*s) : std::nullopt;
            if (!ax)
                return ComparisonReportReadError::invalid;
            report.tolerances.blocking.push_back(*ax);
        }

        const auto *sides_arr = doc["sides"].as_array();
        if (sides_arr == nullptr || sides_arr->size() != 2)
            return ComparisonReportReadError::invalid;
        for (std::size_t i = 0; i < 2; ++i) {
            const auto *st = (*sides_arr)[i].as_table();
            if (st == nullptr)
                return ComparisonReportReadError::invalid;
            const auto label = (*st)["label"].value<std::string>();
            if (!label || *label != (i == 0 ? "a" : "b"))
                return ComparisonReportReadError::invalid;
            const auto provider = (*st)["provider"].value<std::string>();
            const auto family = (*st)["family"].value<std::string>();
            const auto ver = (*st)["declared_version"].value<std::string>();
            const auto bin = (*st)["binary_digest"].value<std::string>();
            const auto cfg = (*st)["config_digest"].value<std::string>();
            const auto rdig = (*st)["runtime_digest"].value<std::string>();
            const auto rver = (*st)["runtime_version"].value<std::string>();
            if (!provider || !family || !ver || !bin || !cfg || !rdig || !rver)
                return ComparisonReportReadError::invalid;
            report.sides[i].core.provider = *provider;
            report.sides[i].core.family = *family;
            report.sides[i].core.declared_version = *ver;
            if (const auto bid = (*st)["backend_id"].value<std::string>())
                report.sides[i].core.backend_id = *bid;
            report.sides[i].core.binary_digest = *bin;
            report.sides[i].core.config_digest = *cfg;
            report.sides[i].runtime_digest = *rdig;
            report.sides[i].runtime_version = *rver;
        }

        const auto *pos_arr = doc["positions"].as_array();
        if (pos_arr == nullptr)
            return ComparisonReportReadError::invalid;
        for (const auto &pnode : *pos_arr) {
            const auto *pt = pnode.as_table();
            if (pt == nullptr)
                return ComparisonReportReadError::invalid;
            const auto position = (*pt)["position"].value<std::int64_t>();
            const auto material = (*pt)["material"].value<std::string>();
            const auto pv_str = (*pt)["verdict"].value<std::string>();
            const auto pv = pv_str ? parse_verdict(*pv_str) : std::nullopt;
            const auto empty_bl = (*pt)["empty_blocking"].value<std::int64_t>();
            const auto *warn_arr = (*pt)["warnings"].as_array();
            const auto *axes_arr = (*pt)["axes"].as_array();
            if (!position || *position < 0 || !material || !pv || !empty_bl || *empty_bl < 0 ||
                warn_arr == nullptr || axes_arr == nullptr || axes_arr->size() != 5)
                return ComparisonReportReadError::invalid;
            PositionResult pos;
            pos.position = static_cast<std::size_t>(*position);
            pos.material = *material;
            pos.verdict = *pv;
            pos.empty_blocking = static_cast<std::uint8_t>(*empty_bl);
            if (const auto inc = (*pt)["incomplete_reason"].value<std::string>())
                pos.incomplete_reason = *inc;
            if (const auto *sel = (*pt)["state_selectors"].as_table()) {
                const auto sa = (*sel)["a"].value<std::string>();
                const auto sb = (*sel)["b"].value<std::string>();
                if (!sa || !sb)
                    return ComparisonReportReadError::invalid;
                pos.state_selectors = std::make_pair(*sa, *sb);
            }
            for (const auto &wn : *warn_arr) {
                const auto ws = wn.value<std::string>();
                if (!ws)
                    return ComparisonReportReadError::invalid;
                pos.warnings.push_back(*ws);
            }
            for (std::size_t ai = 0; ai < 5; ++ai) {
                const auto *at = (*axes_arr)[ai].as_table();
                if (at == nullptr)
                    return ComparisonReportReadError::invalid;
                const auto ax_str = (*at)["axis"].value<std::string>();
                const auto ax = ax_str ? parse_compare_axis(*ax_str) : std::nullopt;
                const auto bl = (*at)["blocking"].value<bool>();
                const auto out_str = (*at)["outcome"].value<std::string>();
                const auto out_val = out_str ? parse_axis_outcome(*out_str) : std::nullopt;
                const auto diffs = (*at)["differences"].value<std::int64_t>();
                const auto max_off = (*at)["max_offset"].value<std::int64_t>();
                if (!ax || !bl || !out_val || !diffs || *diffs < 0 || !max_off || *max_off < 0)
                    return ComparisonReportReadError::invalid;
                AxisResult ar;
                ar.axis = *ax;
                ar.blocking = *bl;
                ar.outcome = *out_val;
                ar.differences = static_cast<std::uint32_t>(*diffs);
                ar.max_offset = static_cast<std::uint32_t>(*max_off);
                if (const auto fd_int = (*at)["first_divergence"].value<std::int64_t>()) {
                    if (*fd_int < 0)
                        return ComparisonReportReadError::invalid;
                    ar.first_divergence = static_cast<std::uint32_t>(*fd_int);
                } else if (const auto fd_str = (*at)["first_divergence"].value<std::string>()) {
                    if (*fd_str != "none")
                        return ComparisonReportReadError::invalid;
                } else {
                    return ComparisonReportReadError::invalid;
                }
                if (const auto *offs = (*at)["event_offsets"].as_array()) {
                    for (const auto &on : *offs) {
                        const auto ov = on.value<std::int64_t>();
                        if (!ov || *ov < 0)
                            return ComparisonReportReadError::invalid;
                        ar.event_offsets.push_back(static_cast<std::uint32_t>(*ov));
                    }
                }
                pos.axes[ai] = std::move(ar);
            }
            report.positions.push_back(std::move(pos));
        }
        return report;
    } catch (const toml::parse_error &) {
        return ComparisonReportReadError::invalid;
    }
}

ComparisonReportReadResult read_comparison_report(const std::filesystem::path &document_path) {
    const auto path = long_path(document_path);
    std::error_code error;
    if (!std::filesystem::exists(path, error))
        return error ? ComparisonReportReadError::unreadable : ComparisonReportReadError::missing;
    const auto size = std::filesystem::file_size(path, error);
    if (error || size > max_comparison_report_bytes)
        return ComparisonReportReadError::unreadable;
    std::ifstream input{path, std::ios::binary};
    if (!input)
        return ComparisonReportReadError::unreadable;
    const std::string text{std::istreambuf_iterator<char>{input}, std::istreambuf_iterator<char>{}};
    if (input.bad())
        return ComparisonReportReadError::unreadable;
    return parse_comparison_report(text);
}

DurablePublishResult write_comparison_report(const std::filesystem::path &path,
                                             const ComparisonReport &report,
                                             DurablePublicationLimits limits) {
    std::error_code error;
    std::filesystem::create_directories(long_path(path.parent_path()), error);
    if (error)
        return DurablePublishError::invalid_target;
    const std::string text = format_comparison_report(report);
    if (text.size() > max_comparison_report_bytes)
        return DurablePublishError::write_failed;
    const auto *begin = reinterpret_cast<const std::byte *>(text.data());
    return publish_durable_file(path, std::span<const std::byte>{begin, text.size()}, limits);
}

std::string format_minos_compare_position(const PositionResult &position) {
    std::ostringstream out;
    out << "minos_compare position=" << position.position
        << " verdict=" << verdict_code(position.verdict);
    for (const auto &ax : position.axes) {
        out << ' ' << compare_axis_code(ax.axis) << '=' << axis_outcome_code(ax.outcome) << ':';
        if (ax.first_divergence)
            out << *ax.first_divergence;
        else
            out << "none";
    }
    return out.str();
}

std::string format_minos_compare_request(const ComparisonReport &report) {
    auto outcome_rank = [](AxisOutcome o) noexcept -> int {
        switch (o) {
        case AxisOutcome::match:
            return 0;
        case AxisOutcome::empty:
            return 1;
        case AxisOutcome::unavailable:
            return 2;
        case AxisOutcome::offset:
            return 3;
        case AxisOutcome::mismatch:
            return 4;
        }
        return 2;
    };

    std::ostringstream out;
    out << "minos_compare request verdict=" << verdict_code(report.verdict)
        << " positions=" << report.positions.size();
    for (std::size_t ai = 0; ai < 5; ++ai) {
        const auto axis = static_cast<CompareAxis>(ai);
        AxisOutcome worst =
            report.positions.empty() ? AxisOutcome::unavailable : AxisOutcome::match;
        std::string first_div = "none";
        for (const auto &pos : report.positions) {
            const auto &ax = pos.axes[ai];
            if (outcome_rank(ax.outcome) > outcome_rank(worst))
                worst = ax.outcome;
            if (first_div == "none" && ax.first_divergence) {
                first_div =
                    std::to_string(pos.position) + "/" + std::to_string(*ax.first_divergence);
            }
        }
        out << ' ' << compare_axis_code(axis) << '=' << axis_outcome_code(worst) << ':'
            << first_div;
    }
    return out.str();
}

int comparison_exit_code(Verdict verdict) noexcept {
    switch (verdict) {
    case Verdict::equivalent:
    case Verdict::equivalent_with_offset:
        return 0;
    case Verdict::divergent:
        return 6;
    case Verdict::incomplete:
        return 2;
    }
    return 2;
}

} // namespace ayther::minos
