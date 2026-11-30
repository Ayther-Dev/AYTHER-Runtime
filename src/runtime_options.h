#pragma once

#include "pause_dialog_options.h"
#include "runtime_error.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <variant>
#include <vector>

namespace ayther::runtime {

inline constexpr int runtime_cli_error_exit_code = exit_code(RuntimeExitCode::cli_usage);

enum class RuntimeOptionErrorCode {
    missing_value,
    empty_value,
    invalid_sign,
    invalid_integer,
    integer_overflow,
    trailing_characters,
    value_out_of_domain,
    malformed_list,
    malformed_core_option,
    // Spec 008 (RF-5.3): --core names a libretro core, which the native
    // provider does not load.
    provider_conflict,
    // An argument that starts with "--" names no option this Runtime knows.
    unknown_option,
};

struct RuntimeOptionError {
    RuntimeOptionErrorCode code{};
    std::string option;
    std::string value;
    std::size_t argument_index{};
};

class RuntimeOptionsParseResult;

struct RuntimeOptions {
    std::string provider = "libretro";
    std::string native_trace_path;
    std::uint32_t native_input_mask{};
    std::uint64_t native_deactivate_at{};
    std::uint64_t native_reactivate_at{};
    bool native_visible{};
    bool native_audio_device{};
    bool native_gpu_probe{};
    std::array<std::optional<std::uint64_t>, 2> native_peripherals{};
    std::optional<std::uint32_t> native_overclock_pct;
    std::optional<std::uint64_t> native_ym_variant;
    double audio_eq_low_db{0.0};
    double audio_eq_mid_db{0.0};
    double audio_eq_high_db{0.0};
    std::string core_path;
    std::string rom_path;
    std::string pack_path;
    std::string rom_revision;
    std::string pack_revision;
    std::string trust_registry_path;
    std::string patch_path;
    std::string profile;
    std::string saves_directory;
    std::string rom_crc32;
    std::string load_state;
    std::string input_map_path;
    // A pad timeline («guion de mando», tools/audio_qa/pad_timeline.h) that
    // drives port 0 from power-on; the run ends with its last frame.
    std::string input_script_path;
    // A CSV with the timing of every displayed frame (dev/perf).
    std::string frame_log_path;
    // Pause-dialog customisation from the launcher: --accent-color,
    // --title and --exit-button-text.
    ayther::PauseDialogOptions pause_dialog;
    std::vector<std::pair<std::string, std::string>> core_options;
    std::optional<std::uint32_t> subsystems;
    std::optional<std::uint32_t> mute_buses;
    std::optional<bool> shaders;
    std::string output;
    std::uint64_t frames_limit{};
    std::vector<std::uint64_t> capture_at;
    bool crash_test{};
    std::string probe_core;
    // Spec 002 (contracts.md C5): with --probe-core, also load this ROM without running it.
    std::string probe_rom;
    // Spec 002 (contracts.md C5): QA build only, probe a pack without starting a game.
    std::string probe_pack;
    std::string manifest_path;
    bool hd_compose{};
    std::optional<std::uint32_t> play_protocol_version;
    bool qa_capabilities{};
    bool qa_session{};
    std::string qa_control_channel;
    std::string qa_data_channel;
    std::string qa_run_id;
    std::string qa_presentation = "none";
    // Spec 002 (contracts.md C1-3, C1-6): the position of the take in the request and whether
    // it is the last one, for the live state and the natural end (RF-2.8).
    std::uint32_t qa_take_position{};
    bool qa_last_take{};
    // Spec 006 (RF-7.3): the window closes itself after the confirmed natural end instead
    // of staying paused for the post-end inspection.
    bool qa_close_at_end{};

    [[nodiscard]] static RuntimeOptionsParseResult parse(int argc, char *const argv[]);
};

class RuntimeOptionsParseResult final {
  public:
    explicit RuntimeOptionsParseResult(RuntimeOptions options);
    explicit RuntimeOptionsParseResult(RuntimeOptionError error);

    [[nodiscard]] RuntimeOptions *options() noexcept;
    [[nodiscard]] const RuntimeOptions *options() const noexcept;
    [[nodiscard]] const RuntimeOptionError *error() const noexcept;

  private:
    std::variant<RuntimeOptions, RuntimeOptionError> result_;
};

[[nodiscard]] std::string describe(const RuntimeOptionError &error);

} // namespace ayther::runtime
