#include "provider_probe.h"

#include <iostream>
#include <string>

namespace qa = ayther::minos;

namespace {

int fail(const std::string &msg) {
    std::cerr << "FAIL: " << msg << "\n";
    return 1;
}

} // namespace

// MD-304: contract test validating `ProviderProbe` (§2.3) JSON parsing for libretro and
// tessera schemas, plus subprocess `--qa-probe-provider` invocation.
int main(int argc, char **argv) {
    if (argc < 2) {
        return fail("usage: minos_provider_probe_test <ayther_runtime-exe>");
    }

    // 1. Validate §2.3 schema parsing for libretro
    {
        const std::string sample_lr =
            "AYTHER_QA_PROVIDER_PROBE "
            "{\"ok\":true,\"provider\":\"libretro\",\"family\":\"synthetic\","
            "\"declared_version\":\"1.0.0\",\"binary_digest\":\"aaaa\","
            "\"config_digest\":\"bbbb\",\"systems_supported\":[\"synthetic\"],"
            "\"rom_system\":\"synthetic\",\"video_region\":\"ntsc\","
            "\"timing_fps\":60.000000,\"pack_supported\":true,"
            "\"deterministic_axes\":[\"inputs\",\"hd\",\"audio\"],"
            "\"available_axes\":[\"inputs\",\"hd\",\"audio\",\"video\",\"game_state\"]}\n";
        const auto parsed = qa::parse_provider_probe_output(sample_lr);
        if (!parsed || !parsed->ok || parsed->provider != "libretro" ||
            parsed->family != "synthetic" || parsed->declared_version != "1.0.0" ||
            parsed->binary_digest != "aaaa" || parsed->config_digest != "bbbb" ||
            parsed->systems_supported != std::vector<std::string>{"synthetic"} ||
            parsed->rom_system != "synthetic" || parsed->video_region != "ntsc" ||
            parsed->timing_fps < 59.0 || !parsed->pack_supported ||
            parsed->deterministic_axes != std::vector<std::string>{"inputs", "hd", "audio"} ||
            parsed->available_axes.size() != 5U) {
            return fail("libretro ProviderProbe §2.3 schema parse mismatch");
        }
    }

    // 2. Validate §2.3 schema parsing for tessera (includes backend_id, tessera_content_digest,
    // pack_supported=false + pack_reason, and all 5 axes)
    {
        const std::string sample_ts =
            "AYTHER_QA_PROVIDER_PROBE "
            "{\"ok\":true,\"provider\":\"tessera\",\"family\":\"tessera\","
            "\"declared_version\":\"0.2.0\",\"binary_digest\":\"build123\","
            "\"config_digest\":\"cfg456\",\"backend_id\":\"megadrive\","
            "\"tessera_content_digest\":\"rom789\",\"systems_supported\":[\"megadrive\",\"sg1000\"]"
            ","
            "\"rom_system\":\"megadrive\",\"video_region\":\"ntsc\","
            "\"timing_fps\":59.922743,\"pack_supported\":false,"
            "\"pack_reason\":\"pack_unsupported_for_provider\","
            "\"deterministic_axes\":[\"inputs\",\"hd\",\"audio\",\"video\",\"game_state\"],"
            "\"available_axes\":[\"inputs\",\"hd\",\"audio\",\"video\",\"game_state\"]}\n";
        const auto parsed = qa::parse_provider_probe_output(sample_ts);
        if (!parsed || !parsed->ok || parsed->provider != "tessera" ||
            parsed->family != "tessera" || parsed->backend_id != "megadrive" ||
            parsed->tessera_content_digest != "rom789" || parsed->systems_supported.size() != 2U ||
            parsed->rom_system != "megadrive" || parsed->video_region != "ntsc" ||
            parsed->timing_fps < 59.0 || parsed->pack_supported ||
            parsed->pack_reason != "pack_unsupported_for_provider" ||
            parsed->deterministic_axes.size() != 5U || parsed->available_axes.size() != 5U) {
            return fail("tessera ProviderProbe §2.3 schema parse mismatch");
        }
    }

#ifdef _WIN32
    // Minos launches Runtime processes only on Windows (runtime_process.cpp).
    // 3. Invoke `ayther_runtime --qa-probe-provider` subprocess (returns structured JSON even on
    // missing ROM/core)
    {
        const auto sub = qa::run_provider_probe_subprocess(argv[1], "libretro", "nonexistent.md",
                                                           "nonexistent.dll");
        if (!sub || sub->ok || sub->provider != "libretro" || sub->error_code.empty()) {
            return fail("subprocess --qa-probe-provider did not emit valid structured JSON");
        }
    }
#else
    (void)argv;
#endif

    // 4. T-PROTO-5: missing backend (including .SG) produces provider_system_unsupported: --rom
    {
        qa::ProviderProbe missing_sg;
        missing_sg.ok = true;
        missing_sg.provider = "tessera";
        missing_sg.systems_supported = {"megadrive"};
        missing_sg.rom_system = "sg1000";
        missing_sg.timing_fps = 60.0;
        const auto issues = qa::validate_provider_probe(missing_sg, false);
        if (issues.size() != 1U || issues[0].field != "--rom" ||
            issues[0].code != "provider_system_unsupported") {
            return fail("T-PROTO-5: expected provider_system_unsupported on --rom for .SG");
        }
    }

    // 5. T-PROTO-6: pack_supported=false produces pack_unsupported_for_provider: --pack
    {
        qa::ProviderProbe no_pack;
        no_pack.ok = true;
        no_pack.provider = "tessera";
        no_pack.systems_supported = {"megadrive"};
        no_pack.rom_system = "megadrive";
        no_pack.timing_fps = 60.0;
        no_pack.pack_supported = false;
        no_pack.pack_reason = "pack_unsupported_for_provider";
        const auto issues = qa::validate_provider_probe(no_pack, true);
        if (issues.size() != 1U || issues[0].field != "--pack" ||
            issues[0].code != "pack_unsupported_for_provider") {
            return fail("T-PROTO-6: expected pack_unsupported_for_provider on --pack");
        }
    }

    return 0;
}
