#include "pad_timeline.h"

#include <iostream>
#include <string>
#include <vector>

namespace qa = ayther::minos;

namespace {

int fail(const std::string &msg) {
    std::cerr << "FAIL: " << msg << "\n";
    return 1;
}

bool expect_error(const std::string_view text, const qa::TimelineParseError expected_err,
                  const std::size_t expected_line, const std::string &label) {
    const auto res = qa::parse_pad_timeline(text);
    if (res.error != expected_err || res.line != expected_line) {
        std::cerr << "FAIL (" << label
                  << "): expected error=" << qa::timeline_parse_error_code(expected_err)
                  << " line=" << expected_line
                  << " got error=" << qa::timeline_parse_error_code(res.error)
                  << " line=" << res.line << "\n";
        return false;
    }
    return true;
}

} // namespace

int main() {
    // T-GRAM-1 & T-GRAM-8 (MD-401): header `timeline 2.0`, quoted paths, comments, unknown version.
    {
        const std::string script =
            "# leading comment\n"
            "\n"
            "timeline 2.0 # version comment\n"
            "start state tessera@0.2 states/boss-tessera.bin # selector with version\n"
            "start state gpgx \"states/boss gpgx.sav\" # quoted path\n"
            "start state \"states/any core.sav\"\n"
            "wait 4f\n";
        const auto res = qa::parse_pad_timeline(script);
        if (res.error != qa::TimelineParseError::none) {
            return fail("T-GRAM-1 valid 2.0 script failed: " +
                        std::string{qa::timeline_parse_error_code(res.error)});
        }
        if (res.timeline.format_version != qa::TimelineFormatVersion::v2_0 ||
            res.timeline.start.kind != qa::TimelineStartKind::state ||
            res.timeline.start.entries.size() != 3U) {
            return fail("T-GRAM-1 unexpected start entries count");
        }
        if (!res.timeline.start.entries[0].selector ||
            res.timeline.start.entries[0].selector->normalized != "tessera@0.2" ||
            res.timeline.start.entries[0].state_path != "states/boss-tessera.bin") {
            return fail("T-GRAM-1 entry 0 mismatch");
        }
        if (!res.timeline.start.entries[1].selector ||
            res.timeline.start.entries[1].selector->normalized != "gpgx" ||
            res.timeline.start.entries[1].state_path != "states/boss gpgx.sav") {
            return fail("T-GRAM-1 entry 1 quoted path mismatch");
        }
        if (res.timeline.start.entries[2].selector.has_value() ||
            res.timeline.start.entries[2].state_path != "states/any core.sav") {
            return fail("T-GRAM-1 entry 2 unselector quoted path mismatch");
        }
        if (!expect_error("timeline 3.0\nwait 1f\n",
                          qa::TimelineParseError::timeline_version_unsupported, 1U,
                          "T-GRAM-8 unknown version") ||
            !expect_error("timeline\nwait 1f\n",
                          qa::TimelineParseError::timeline_version_unsupported, 1U,
                          "T-GRAM-8 missing version") ||
            !expect_error("wait 1f\ntimeline 2.0\n", qa::TimelineParseError::unknown_keyword, 2U,
                          "T-GRAM-8 header after step")) {
            return 1;
        }
    }

    // T-GRAM-2 (MD-402): version normalization (A-2) and prefix matching.
    {
        const auto v1 = qa::normalize_core_version("V0.2");
        const auto v2 = qa::normalize_core_version("0.2");
        const auto v3 = qa::normalize_core_version("0.2.0-rc.12");
        if (!v1 || !v2 || *v1 != *v2 || *v1 != std::vector<std::string>{"0", "2"}) {
            return fail("T-GRAM-2 V0.2 / 0.2 normalization mismatch");
        }
        if (!v3 || *v3 != std::vector<std::string>{"0", "2", "0", "rc", "12"}) {
            return fail("T-GRAM-2 0.2.0-rc.12 normalization mismatch");
        }
        if (qa::normalize_core_version("").has_value() ||
            qa::normalize_core_version("0.2!").has_value()) {
            return fail("T-GRAM-2 invalid versions should return nullopt");
        }
        const qa::TimelineStateSelector sel{"tessera", *v2, "tessera@0.2"};
        if (qa::match_state_selector(sel, "tessera", "0.2.0") != 3 ||
            qa::match_state_selector(sel, "tessera", "0.2.0-rc.12") != 3 ||
            qa::match_state_selector(sel, "tessera", "0.20.0").has_value()) {
            return fail("T-GRAM-2 selector prefix matching failed");
        }
        if (!expect_error("timeline 2.0\nstart state tessera@ x.bin\nwait 1f\n",
                          qa::TimelineParseError::start_invalid_core_version, 2U,
                          "T-GRAM-2 empty version") ||
            !expect_error("timeline 2.0\nstart state tessera@0.2! x.bin\nwait 1f\n",
                          qa::TimelineParseError::start_invalid_core_version, 2U,
                          "T-GRAM-2 bad char in version")) {
            return 1;
        }
    }

    // T-GRAM-3..5 & T-LIM-1 (MD-403): duplicate normalized selector, mixed kinds, after step, >16.
    {
        if (!expect_error("timeline 2.0\nstart state Tessera@v0.2 a.bin\n"
                          "start state tessera@0.2 b.bin\nwait 1f\n",
                          qa::TimelineParseError::start_duplicate_selector, 3U,
                          "T-GRAM-3 duplicate normalized selector") ||
            !expect_error("timeline 2.0\nstart power_on\nstart state tessera a.bin\nwait 1f\n",
                          qa::TimelineParseError::start_mixed_kinds, 3U,
                          "T-GRAM-4 power_on then state") ||
            !expect_error("timeline 2.0\nstart state tessera a.bin\nstart power_on\nwait 1f\n",
                          qa::TimelineParseError::start_mixed_kinds, 3U,
                          "T-GRAM-4 state then power_on") ||
            !expect_error("timeline 2.0\nwait 1f\nstart power_on\n",
                          qa::TimelineParseError::start_after_step, 3U,
                          "T-GRAM-5 start after step")) {
            return 1;
        }

        std::string sixteen = "timeline 2.0\n";
        for (int i = 0; i < 16; ++i) {
            sixteen +=
                "start state tessera@" + std::to_string(i) + " s" + std::to_string(i) + ".bin\n";
        }
        sixteen += "wait 1f\n";
        const auto ok16 = qa::parse_pad_timeline(sixteen);
        if (ok16.error != qa::TimelineParseError::none ||
            ok16.timeline.start.entries.size() != 16U) {
            return fail("T-LIM-1 16 start entries should be accepted");
        }
        const std::string seventeen =
            "timeline 2.0\n" +
            sixteen.substr(std::string("timeline 2.0\n").size(),
                           sixteen.size() - std::string("timeline 2.0\nwait 1f\n").size()) +
            "start state tessera@16 s16.bin\nwait 1f\n";
        if (!expect_error(seventeen, qa::TimelineParseError::start_limit_exceeded, 18U,
                          "T-LIM-1 17 start entries")) {
            return 1;
        }
    }

    // T-GRAM-6 (MD-404): unknown family or `unlisted`.
    if (!expect_error("timeline 2.0\nstart state snes x.sav\nwait 1f\n",
                      qa::TimelineParseError::start_unknown_core_family, 2U,
                      "T-GRAM-6 unknown family") ||
        !expect_error("timeline 2.0\nstart state unlisted x.sav\nwait 1f\n",
                      qa::TimelineParseError::start_unknown_core_family, 2U,
                      "T-GRAM-6 unlisted family")) {
        return 1;
    }

    // T-GRAM-7 (MD-405): 006 compatibility (`start state gpgx jefe.sav` without header keeps full
    // path; compiled button masks match byte-for-byte).
    {
        const auto v1 = qa::parse_pad_timeline(
            "start state gpgx jefe.sav\ndown a\nwait 2f\npress b+start 3f\nup a\nwait 1f\n");
        const auto v2 = qa::parse_pad_timeline(
            "timeline 2.0\nstart state \"gpgx jefe.sav\"\ndown a\nwait 2f\npress b+start 3f\n"
            "up a\nwait 1f\n");
        if (v1.error != qa::TimelineParseError::none ||
            v1.timeline.format_version != qa::TimelineFormatVersion::v1_0 ||
            v1.timeline.start.state_path != "gpgx jefe.sav" ||
            v2.error != qa::TimelineParseError::none) {
            return fail("T-GRAM-7 006 compatibility parse failed");
        }
        const auto c1 = qa::compile_pad_timeline(v1.timeline, 60.0);
        const auto c2 = qa::compile_pad_timeline(v2.timeline, 60.0);
        if (c1.error != qa::TimelineCompileError::none ||
            c2.error != qa::TimelineCompileError::none ||
            c1.compiled.input_bytes != c2.compiled.input_bytes ||
            c1.compiled.buttons != c2.compiled.buttons) {
            return fail("T-GRAM-7 compiled masks do not match byte-for-byte");
        }
    }

    // T-SEL-1 (MD-406, RF-4.5): Tessera 0.2.1, Tessera 0.3.0, gpgx.
    {
        const std::string script = "timeline 2.0\n"
                                   "start state tessera@0.2 states/boss-02.bin\n"
                                   "start state tessera states/boss-any-tessera.bin\n"
                                   "start state gpgx states/boss-gpgx.sav\n"
                                   "start state states/fallback.sav\n"
                                   "wait 2f\n";
        const auto parsed = qa::parse_pad_timeline(script);
        if (parsed.error != qa::TimelineParseError::none) {
            return fail("T-SEL-1 parse failed");
        }
        const std::filesystem::path tl_file{"C:/qa/timelines/boss.timeline"};

        const auto r_t021 =
            qa::resolve_timeline_state_for_core(parsed.timeline, tl_file, "tessera", "0.2.1");
        if (!r_t021.ok || r_t021.selector_text != "tessera@0.2" ||
            r_t021.state_path.generic_string() != "C:/qa/timelines/states/boss-02.bin") {
            return fail("T-SEL-1 tessera 0.2.1 resolution mismatch");
        }
        const auto r_t030 =
            qa::resolve_timeline_state_for_core(parsed.timeline, tl_file, "tessera", "0.3.0");
        if (!r_t030.ok || r_t030.selector_text != "tessera" ||
            r_t030.state_path.generic_string() != "C:/qa/timelines/states/boss-any-tessera.bin") {
            return fail("T-SEL-1 tessera 0.3.0 resolution mismatch");
        }
        const auto r_gpgx =
            qa::resolve_timeline_state_for_core(parsed.timeline, tl_file, "gpgx", "1.7.4");
        if (!r_gpgx.ok || r_gpgx.selector_text != "gpgx" ||
            r_gpgx.state_path.generic_string() != "C:/qa/timelines/states/boss-gpgx.sav") {
            return fail("T-SEL-1 gpgx resolution mismatch");
        }
    }

    // T-SEL-2 (MD-406, RF-4.6): no match -> !ok with family, version, and entries in diagnostic.
    {
        const auto parsed = qa::parse_pad_timeline(
            "timeline 2.0\nstart state gpgx a.sav\nstart state tessera@0.2 b.bin\nwait 1f\n");
        const auto r_miss =
            qa::resolve_timeline_state_for_core(parsed.timeline, "t.tl", "tessera", "0.3.0");
        if (r_miss.ok || r_miss.diagnostic.find("family=tessera") == std::string::npos ||
            r_miss.diagnostic.find("version=0.3.0") == std::string::npos ||
            r_miss.diagnostic.find("entries=gpgx,tessera@0.2") == std::string::npos) {
            return fail("T-SEL-2 missing-for-core diagnostic mismatch: " + r_miss.diagnostic);
        }
    }

    // T-SEL-4 (MD-407, RF-4.7): a core without declared version only matches unversioned entries.
    {
        const auto parsed = qa::parse_pad_timeline(
            "timeline 2.0\nstart state tessera@0.2 a.bin\nstart state tessera b.bin\nwait 1f\n");
        const auto r_nover =
            qa::resolve_timeline_state_for_core(parsed.timeline, "t.tl", "tessera", "");
        if (!r_nover.ok || r_nover.selector_text != "tessera" ||
            r_nover.state_path.filename() != "b.bin") {
            return fail("T-SEL-4 unversioned core matched versioned entry");
        }
        const auto parsed_only_ver =
            qa::parse_pad_timeline("timeline 2.0\nstart state tessera@0.2 a.bin\nwait 1f\n");
        const auto r_nomatch =
            qa::resolve_timeline_state_for_core(parsed_only_ver.timeline, "t.tl", "tessera", "");
        if (r_nomatch.ok) {
            return fail("T-SEL-4 unversioned core should not match versioned-only entry");
        }
    }

    return 0;
}
