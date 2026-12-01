#include "runtime_options.h"

#include <cstdint>
#include <cstdio>
#include <initializer_list>
#include <string>
#include <string_view>
#include <vector>

namespace {

int passed = 0;
int failed = 0;

void check(const bool condition, const char *description) {
    if (condition) {
        ++passed;
    } else {
        ++failed;
    }
    std::printf("  [%s] %s\n", condition ? " OK " : "FAIL", description);
}

ayther::runtime::RuntimeOptionsParseResult
parse(const std::initializer_list<std::string_view> arguments) {
    std::vector<std::string> storage;
    storage.reserve(arguments.size());
    for (const std::string_view argument : arguments) {
        storage.emplace_back(argument);
    }

    std::vector<char *> argv;
    argv.reserve(storage.size());
    for (std::string &argument : storage) {
        argv.push_back(argument.data());
    }

    return ayther::runtime::RuntimeOptions::parse(static_cast<int>(argv.size()), argv.data());
}

void expect_error(const std::initializer_list<std::string_view> arguments,
                  const ayther::runtime::RuntimeOptionErrorCode expected_code,
                  const std::string_view expected_option, const char *description) {
    const auto parsed = parse(arguments);
    const auto *error = parsed.error();
    check(error != nullptr, description);
    if (error == nullptr) {
        return;
    }
    check(error->code == expected_code, "error has the expected typed code");
    check(error->option == expected_option, "error identifies the CLI option");
    check(!ayther::runtime::describe(*error).empty(), "error has a human-readable diagnostic");
}

} // namespace

int main() {
    using ayther::runtime::RuntimeOptionErrorCode;

    std::printf("== runtime_options_test (MAD-006) ==\n");

    {
        const auto parsed = parse({"ayther_runtime", "--provider", "tessera", "--rom", "fixture.md",
                                   "--pack", "fixture.ay", "--native-input-mask", "255",
                                   "--native-deactivate-at", "2", "--native-reactivate-at", "4"});
        const auto *options = parsed.options();
        check(options != nullptr && options->provider == "tessera" && options->core_path.empty() &&
                  options->rom_path == "fixture.md" && options->pack_path == "fixture.ay" &&
                  options->native_input_mask == 255U && options->native_deactivate_at == 2U &&
                  options->native_reactivate_at == 4U,
              "native provider accepts content and pack without a libretro core");
    }
    {
        const auto parsed = parse({"ayther_runtime", "--provider", "tessera", "--native-visible",
                                   "--native-audio-device", "--native-gpu-probe"});
        check(parsed.options() && parsed.options()->native_visible &&
                  parsed.options()->native_audio_device && parsed.options()->native_gpu_probe,
              "native presentation and audio devices are explicit");
    }
    expect_error({"ayther_runtime", "--provider", "unknown"},
                 RuntimeOptionErrorCode::value_out_of_domain, "--provider",
                 "unknown provider is rejected");
    expect_error({"ayther_runtime", "--provider", "tessera", "--core", "x.dll", "--rom", "r.md"},
                 RuntimeOptionErrorCode::provider_conflict, "--core",
                 "--core with --provider tessera is a provider conflict (RF-5.3)");
    expect_error({"ayther_runtime", "--core", "x.dll", "--provider", "tessera", "--rom", "r.md"},
                 RuntimeOptionErrorCode::provider_conflict, "--core",
                 "the conflict does not depend on argument order");
    {
        const auto parsed = parse({"ayther_runtime", "--provider", "tessera", "positional.md"});
        check(parsed.options() && parsed.options()->rom_path == "positional.md" &&
                  parsed.options()->core_path.empty() && parsed.options()->frames_limit == 0U &&
                  parsed.options()->native_trace_path.empty(),
              "with tessera a lone positional is the ROM and --frames/--native-trace are optional");
    }
    expect_error({"ayther_runtime", "--native-input-mask", "256"},
                 RuntimeOptionErrorCode::value_out_of_domain, "--native-input-mask",
                 "native input mask cannot exceed the eight-control contract");
    expect_error({"ayther_runtime", "--native-deactivate-at", "2"},
                 RuntimeOptionErrorCode::value_out_of_domain, "--provider",
                 "native controls cannot be silently ignored by libretro");

    const auto revisions =
        parse({"ayther_runtime", "--rom-revision", "rom-token", "--pack-revision", "pack-token"});
    check(revisions.options() && revisions.options()->rom_revision == "rom-token" &&
              revisions.options()->pack_revision == "pack-token",
          "reservation tokens are preserved independently");
    expect_error({"ayther_runtime", "--rom-revision"}, RuntimeOptionErrorCode::missing_value,
                 "--rom-revision", "a requested ROM reservation requires a token");
    expect_error({"ayther_runtime", "--pack-revision", ""}, RuntimeOptionErrorCode::empty_value,
                 "--pack-revision", "an empty pack token cannot silently disable reservation");

    {
        const auto parsed = parse({
            "ayther_runtime",
            "--core",
            "core.dll",
            "--rom",
            "game.rom",
            "--subsystems",
            "4294967295",
            "--mute-buses",
            "17",
            "--frames",
            "0",
            "--capture-at",
            "1,42,18446744073709551615",
            "--play-protocol-version",
            "1",
            "--input-map",
            "controls.toml",
        });
        const auto *options = parsed.options();
        check(options != nullptr, "all numeric options accept valid values");
        if (options != nullptr) {
            check(options->subsystems == UINT32_MAX,
                  "--subsystems accepts the complete uint32_t domain");
            check(options->mute_buses == 17u, "--mute-buses parses a uint32_t mask");
            check(options->frames_limit == 0u,
                  "--frames 0 preserves the unlimited-session meaning");
            check(options->capture_at == std::vector<std::uint64_t>{1u, 42u, UINT64_MAX},
                  "--capture-at parses a non-empty positive list");
            check(options->play_protocol_version == 1u,
                  "Play can negotiate the status protocol before startup");
            check(options->input_map_path == "controls.toml",
                  "Play can pass the per-session input map");
        }
    }

    {
        const auto parsed = parse({
            "ayther_runtime",
            "positional-core",
            "positional-rom",
            "--subsystems",
            "0",
            "--mute-buses",
            "0",
            "--frames",
            "25",
            "--capture-at",
            "7",
            "--shaders",
            "--core-option",
            "region=ntsc",
        });
        const auto *options = parsed.options();
        check(options != nullptr, "valid mixed options parse successfully");
        if (options != nullptr) {
            check(options->core_path == "positional-core" && options->rom_path == "positional-rom",
                  "legacy positional core and ROM remain supported");
            check(options->subsystems == 0u && options->mute_buses == 0u,
                  "explicit zero masks remain distinguishable from absence");
            check(options->frames_limit == 25u, "--frames accepts a positive bounded run");
            check(options->capture_at == std::vector<std::uint64_t>{7u},
                  "--capture-at accepts one positive frame");
            check(options->shaders == true, "non-numeric options remain part of RuntimeOptions");
            check(options->core_options.size() == 1u &&
                      options->core_options.front().first == "region" &&
                      options->core_options.front().second == "ntsc",
                  "repeatable core options remain structured");
        }
    }

    expect_error({"ayther_runtime", "--subsystems"}, RuntimeOptionErrorCode::missing_value,
                 "--subsystems", "--subsystems rejects a missing value");
    expect_error({"ayther_runtime", "--subsystems", "-1"}, RuntimeOptionErrorCode::invalid_sign,
                 "--subsystems", "--subsystems rejects negatives");
    expect_error({"ayther_runtime", "--subsystems", "4294967296"},
                 RuntimeOptionErrorCode::integer_overflow, "--subsystems",
                 "--subsystems rejects uint32_t overflow");
    expect_error({"ayther_runtime", "--subsystems", "12mask"},
                 RuntimeOptionErrorCode::trailing_characters, "--subsystems",
                 "--subsystems rejects trailing text");

    expect_error({"ayther_runtime", "--mute-buses", ""}, RuntimeOptionErrorCode::empty_value,
                 "--mute-buses", "--mute-buses rejects an empty value");
    expect_error({"ayther_runtime", "--mute-buses", "+1"}, RuntimeOptionErrorCode::invalid_sign,
                 "--mute-buses", "--mute-buses rejects an explicit plus sign");
    expect_error({"ayther_runtime", "--mute-buses", "none"},
                 RuntimeOptionErrorCode::invalid_integer, "--mute-buses",
                 "--mute-buses rejects non-numeric text");
    expect_error({"ayther_runtime", "--mute-buses", "4294967296"},
                 RuntimeOptionErrorCode::integer_overflow, "--mute-buses",
                 "--mute-buses rejects uint32_t overflow");

    expect_error({"ayther_runtime", "--frames"}, RuntimeOptionErrorCode::missing_value, "--frames",
                 "--frames rejects a missing value");
    expect_error({"ayther_runtime", "--frames", "--capture-at", "1"},
                 RuntimeOptionErrorCode::missing_value, "--frames",
                 "--frames detects a following option instead of a value");
    expect_error({"ayther_runtime", "--frames", "-1"}, RuntimeOptionErrorCode::invalid_sign,
                 "--frames", "--frames rejects negatives");
    expect_error({"ayther_runtime", "--frames", "18446744073709551616"},
                 RuntimeOptionErrorCode::integer_overflow, "--frames",
                 "--frames rejects uint64_t overflow");
    expect_error({"ayther_runtime", "--frames", "12foo"},
                 RuntimeOptionErrorCode::trailing_characters, "--frames",
                 "--frames rejects trailing text");

    expect_error({"ayther_runtime", "--capture-at"}, RuntimeOptionErrorCode::missing_value,
                 "--capture-at", "--capture-at rejects a missing list");
    expect_error({"ayther_runtime", "--capture-at", ""}, RuntimeOptionErrorCode::empty_value,
                 "--capture-at", "--capture-at rejects an empty list");
    expect_error({"ayther_runtime", "--capture-at", "0"},
                 RuntimeOptionErrorCode::value_out_of_domain, "--capture-at",
                 "--capture-at requires strictly positive frames");
    expect_error({"ayther_runtime", "--capture-at", "1,-2"}, RuntimeOptionErrorCode::invalid_sign,
                 "--capture-at", "--capture-at rejects negative elements");
    expect_error({"ayther_runtime", "--capture-at", "18446744073709551616"},
                 RuntimeOptionErrorCode::integer_overflow, "--capture-at",
                 "--capture-at rejects uint64_t overflow");
    expect_error({"ayther_runtime", "--capture-at", "1,2x"},
                 RuntimeOptionErrorCode::trailing_characters, "--capture-at",
                 "--capture-at rejects element trailing text");
    expect_error({"ayther_runtime", "--capture-at", ",1"}, RuntimeOptionErrorCode::malformed_list,
                 "--capture-at", "--capture-at rejects a leading comma");
    expect_error({"ayther_runtime", "--capture-at", "1,"}, RuntimeOptionErrorCode::malformed_list,
                 "--capture-at", "--capture-at rejects a trailing comma");
    expect_error({"ayther_runtime", "--capture-at", "1,,2"}, RuntimeOptionErrorCode::malformed_list,
                 "--capture-at", "--capture-at rejects repeated commas");

    expect_error({"ayther_runtime", "--input-map"}, RuntimeOptionErrorCode::missing_value,
                 "--input-map", "--input-map rejects a missing path");
    expect_error({"ayther_runtime", "--input-map", ""}, RuntimeOptionErrorCode::empty_value,
                 "--input-map", "--input-map rejects an empty path");

    check(ayther::runtime::runtime_cli_error_exit_code == 64,
          "malformed CLI input has the stable documented exit code 64");
    expect_error({"ayther_runtime", "--trust-registry"}, RuntimeOptionErrorCode::missing_value,
                 "--trust-registry", "registry needs a path");
    expect_error({"ayther_runtime", "--trust-registry", ""}, RuntimeOptionErrorCode::empty_value,
                 "--trust-registry", "registry path cannot be empty");
    const auto trusted = parse({"ayther_runtime", "--trust-registry", "trust files/keys.toml"});
    check(trusted.options() && trusted.options()->trust_registry_path == "trust files/keys.toml",
          "registry path with spaces is preserved");

    const auto ordinary =
        parse({"ayther_runtime", "--core", "core.dll", "--rom", "game.rom", "--pack", "pack.ay",
               "--manifest", "launch.toml", "--saves-dir", "saves", "--rom-crc32", "1234abcd"});
    check(ordinary.options() && !ordinary.options()->qa_session &&
              !ordinary.options()->qa_capabilities &&
              ordinary.options()->qa_control_channel.empty() &&
              ordinary.options()->qa_data_channel.empty() && ordinary.options()->qa_run_id.empty(),
          "ordinary Play arguments keep the existing Runtime path without QA mode");

    const auto qa_session =
        parse({"ayther_runtime", "--qa-session", "--qa-control-channel", "101", "--qa-data-channel",
               "202", "--qa-run-id", "run-qa170", "--core", "core.dll", "--rom", "game.rom"});
    check(qa_session.options() && qa_session.options()->qa_session &&
              qa_session.options()->qa_control_channel == "101" &&
              qa_session.options()->qa_data_channel == "202" &&
              qa_session.options()->qa_run_id == "run-qa170",
          "QA session options remain typed and separate from ordinary launch");
    const auto qa_capabilities = parse({"ayther_runtime", "--qa-capabilities"});
    const auto visible = parse({"ayther_runtime", "--qa-session", "--qa-presentation", "visible"});
    check(visible.options() && visible.options()->qa_presentation == "visible",
          "QA visible presentation is parsed explicitly");
    expect_error({"ayther_runtime", "--qa-presentation", "invalid"},
                 RuntimeOptionErrorCode::value_out_of_domain, "--qa-presentation",
                 "invalid QA presentation is rejected");
    check(qa_capabilities.options() && qa_capabilities.options()->qa_capabilities,
          "QA capability query is an explicit mode");
    // Spec 002, BR-135 (contracts.md C1-3, C1-6): the supervisor tells the Runtime the
    // position of its take in the request and whether it is the last one.
    const auto take =
        parse({"ayther_runtime", "--qa-session", "--qa-take-position", "3", "--qa-last-take"});
    check(take.options() && take.options()->qa_take_position == 3U && take.options()->qa_last_take,
          "RF-2.3: the take position and the last take are parsed");
    const auto single = parse({"ayther_runtime", "--qa-session"});
    check(single.options() && single.options()->qa_take_position == 0U &&
              !single.options()->qa_last_take,
          "without them the take is the first and not the last");
    // Spec 006 (RF-7.3): the supervisor can ask the window to close itself at the end.
    const auto closing = parse({"ayther_runtime", "--qa-session", "--qa-close-at-end"});
    check(closing.options() && closing.options()->qa_close_at_end &&
              !single.options()->qa_close_at_end,
          "spec 006 RF-7.3: --qa-close-at-end is parsed and is off by default");
    expect_error({"ayther_runtime", "--qa-take-position", "-1"},
                 RuntimeOptionErrorCode::invalid_sign, "--qa-take-position",
                 "a negative take position is rejected");
    // Spec 002 (contracts.md C5): the core probe can also load a ROM.
    const auto rom_probe = parse({"ayther_runtime", "--probe-core", "core.dll", "--probe-rom",
                                  "game.md", "--core-option", "region=pal"});
    check(rom_probe.options() && rom_probe.options()->probe_core == "core.dll" &&
              rom_probe.options()->probe_rom == "game.md" &&
              rom_probe.options()->core_options.size() == 1U,
          "the ROM probe keeps the ROM and the core options of the launch");
    expect_error({"ayther_runtime", "--probe-core", "core.dll", "--probe-rom"},
                 RuntimeOptionErrorCode::missing_value, "--probe-rom", "the ROM probe needs a ROM");
    expect_error({"ayther_runtime", "--qa-control-channel"}, RuntimeOptionErrorCode::missing_value,
                 "--qa-control-channel", "QA control channel needs a token");

    // An unknown "--" option is an error, not a positional core or ROM path.
    expect_error({"ayther_runtime", "--core", "core.dll", "--rom", "game.md", "--colour", "red"},
                 RuntimeOptionErrorCode::unknown_option, "--colour",
                 "an unknown option is rejected");
    expect_error({"ayther_runtime", "--", "core.dll", "game.md"},
                 RuntimeOptionErrorCode::unknown_option, "--", "a bare -- is rejected");
    {
        const auto legacy = parse({"ayther_runtime", "core.dll", "game.md"});
        check(legacy.options() && legacy.options()->core_path == "core.dll" &&
                  legacy.options()->rom_path == "game.md",
              "the legacy positional form still works");
    }

    // Pause dialog customisation from the launcher.
    {
        const auto defaults = parse({"ayther_runtime", "--core", "core.dll", "--rom", "game.md"});
        const auto *options = defaults.options();
        check(options != nullptr && options->pause_dialog.accent_rgb == 0xFF7300U &&
                  options->pause_dialog.accent_text_rgb == 0xFFFFFFU &&
                  options->pause_dialog.title == "Runtime" &&
                  options->pause_dialog.exit_button_text == "Salir",
              "the pause dialog defaults to #FF7300, white labels, «Runtime» and «Salir»");
    }
    {
        const auto custom =
            parse({"ayther_runtime", "--core", "core.dll", "--rom", "game.md", "--accent-color",
                   "#facc2d", "--accent-text", "#1b1a10", "--title", "AYTHER PLAY CE",
                   "--exit-button-text", "Volver al launcher"});
        const auto *options = custom.options();
        check(options != nullptr && options->pause_dialog.accent_rgb == 0xFACC2DU &&
                  options->pause_dialog.accent_text_rgb == 0x1B1A10U &&
                  options->pause_dialog.title == "AYTHER PLAY CE" &&
                  options->pause_dialog.exit_button_text == "Volver al launcher",
              "the launcher sets the accent, caption and exit label");
        const auto bare = parse({"ayther_runtime", "--accent-color", "00FF7f"});
        check(bare.options() && bare.options()->pause_dialog.accent_rgb == 0x00FF7FU,
              "the accent accepts RRGGBB without '#'");
    }
    for (const std::string_view bad : {"#FB2C3", "#FB2C366", "#GG2C36", "red", "#"}) {
        expect_error({"ayther_runtime", "--accent-color", bad},
                     RuntimeOptionErrorCode::value_out_of_domain, "--accent-color",
                     "the accent must be #RRGGBB");
    }
    expect_error({"ayther_runtime", "--accent-text", "white"},
                 RuntimeOptionErrorCode::value_out_of_domain, "--accent-text",
                 "the label colour must be #RRGGBB");
    expect_error({"ayther_runtime", "--accent-text"}, RuntimeOptionErrorCode::missing_value,
                 "--accent-text", "the label colour needs a value");
    expect_error({"ayther_runtime", "--accent-color", ""}, RuntimeOptionErrorCode::empty_value,
                 "--accent-color", "the accent cannot be empty");
    expect_error({"ayther_runtime", "--title", ""}, RuntimeOptionErrorCode::empty_value, "--title",
                 "the caption cannot be empty");
    expect_error({"ayther_runtime", "--exit-button-text"}, RuntimeOptionErrorCode::missing_value,
                 "--exit-button-text", "the exit label needs a value");

    {
        const auto demand = parse({"ayther_runtime", "--provider", "tessera", "--frames", "10",
                                   "--native-peripheral", "0:team_player", "--native-peripheral",
                                   "1:mega_mouse", "--native-overclock", "200", "--native-ym",
                                   "ym3438", "--audio-eq-low", "4.5", "--audio-eq-mid", "-2.0",
                                   "--audio-eq-high", "3.0", "game.bin"});
        const auto *o = demand.options();
        check(o != nullptr && o->native_peripherals[0] == 2U && o->native_peripherals[1] == 4U &&
                  o->native_overclock_pct == 200U && o->native_ym_variant == 1U &&
                  o->audio_eq_low_db == 4.5 && o->audio_eq_mid_db == -2.0 &&
                  o->audio_eq_high_db == 3.0,
              "phase 7 on-demand native and audio EQ options parse");
    }
    expect_error({"ayther_runtime", "--native-overclock", "50"},
                 RuntimeOptionErrorCode::value_out_of_domain, "--native-overclock",
                 "overclock below 100 is rejected");
    expect_error({"ayther_runtime", "--native-ym", "ym2413"},
                 RuntimeOptionErrorCode::value_out_of_domain, "--native-ym",
                 "unknown YM variant is rejected");
    expect_error({"ayther_runtime", "--audio-eq-low", "20.0"},
                 RuntimeOptionErrorCode::value_out_of_domain, "--audio-eq-low",
                 "EQ gain out of [-12, 12] dB is rejected");

    std::printf("\n%d passed, %d failed\n", passed, failed);
    return failed == 0 ? 0 : 1;
}
