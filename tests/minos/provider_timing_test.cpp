#include "pad_timeline.h"
#include "provider_probe.h"
#include "replay_duration_limit.h"

#include <iostream>
#include <string>
#include <variant>

namespace qa = ayther::minos;

namespace {

int fail(const std::string &msg) {
    std::cerr << "FAIL: " << msg << "\n";
    return 1;
}

} // namespace

// T-PROTO-7 (MD-310, RF-3.5): confirms effective fps & region, rejects missing timing with
// `provider_timing_unavailable`, and compiles pad timelines with effective provider fps.
int main() {
    // 1. Missing timing -> provider_timing_unavailable on --runtime
    {
        qa::ProviderProbe p;
        p.ok = false;
        p.error_code = "provider_timing_unavailable";
        const auto issues = qa::validate_provider_probe(p, false);
        if (issues.size() != 1U || issues[0].field != "--runtime" ||
            issues[0].code != "provider_timing_unavailable") {
            return fail("T-PROTO-7: expected provider_timing_unavailable on --runtime");
        }

        qa::ProviderProbe zero_fps;
        zero_fps.ok = true;
        zero_fps.timing_fps = 0.0;
        const auto zero_issues = qa::validate_provider_probe(zero_fps, false);
        if (zero_issues.size() != 1U || zero_issues[0].field != "--runtime" ||
            zero_issues[0].code != "provider_timing_unavailable") {
            return fail("T-PROTO-7: zero timing_fps must produce provider_timing_unavailable");
        }
    }

    // 2. Duration limits use effective provider fps (50 fps PAL vs 60 fps NTSC)
    {
        // 45000 frames at 50 fps = 900.0s (fits); 45001 frames at 50 fps > 900s (exceeds)
        const auto ok_pal = qa::validate_replay_duration(45000, 50.0);
        const auto over_pal = qa::validate_replay_duration(45001, 50.0);
        if (ok_pal.error != qa::ReplayDurationError::none ||
            over_pal.error == qa::ReplayDurationError::none) {
            return fail("T-PROTO-7: duration limit did not respect effective 50.0 fps");
        }
    }

    // 3. Compiled timeline uses effective provider fps (A-7)
    {
        const auto parsed = qa::parse_pad_timeline("start power_on\nwait 1s\n");
        if (parsed.error != qa::TimelineParseError::none) {
            return fail("failed to parse sample pad timeline");
        }
        const auto compiled_pal = qa::compile_pad_timeline(parsed.timeline, 50.0);
        const auto compiled_ntsc = qa::compile_pad_timeline(parsed.timeline, 60.0);
        if (compiled_pal.error != qa::TimelineCompileError::none ||
            compiled_ntsc.error != qa::TimelineCompileError::none ||
            compiled_pal.compiled.frames != 50U || compiled_ntsc.compiled.frames != 60U) {
            return fail("T-PROTO-7: compiled_timeline did not scale with effective fps");
        }
    }

    return 0;
}
