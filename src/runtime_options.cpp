#include "runtime_options.h"

#include <charconv>
#include <cmath>
#include <cstdlib>
#include <optional>
#include <string_view>
#include <system_error>
#include <type_traits>
#include <utility>
#include <variant>

namespace ayther::runtime {

namespace {

using ValueResult = std::variant<std::string_view, RuntimeOptionError>;

[[nodiscard]] RuntimeOptionError make_error(const RuntimeOptionErrorCode code,
                                            const std::string_view option,
                                            const std::string_view value,
                                            const std::size_t argument_index) {
    return RuntimeOptionError{code, std::string{option}, std::string{value}, argument_index};
}

template <typename UInt> using UnsignedResult = std::variant<UInt, RuntimeOptionError>;

template <typename UInt>
[[nodiscard]] UnsignedResult<UInt>
parse_unsigned(const std::string_view text, const std::string_view option,
               const std::size_t argument_index, const bool require_positive = false) {
    static_assert(std::is_unsigned_v<UInt>);

    if (text.empty()) {
        return make_error(RuntimeOptionErrorCode::empty_value, option, text, argument_index);
    }
    if (text.front() == '+' || text.front() == '-') {
        return make_error(RuntimeOptionErrorCode::invalid_sign, option, text, argument_index);
    }

    UInt value{};
    const char *const begin = text.data();
    const char *const end = begin + text.size();
    const auto parsed = std::from_chars(begin, end, value, 10);
    if (parsed.ec == std::errc::invalid_argument) {
        return make_error(RuntimeOptionErrorCode::invalid_integer, option, text, argument_index);
    }
    if (parsed.ec == std::errc::result_out_of_range) {
        return make_error(RuntimeOptionErrorCode::integer_overflow, option, text, argument_index);
    }
    if (parsed.ptr != end) {
        return make_error(RuntimeOptionErrorCode::trailing_characters, option, text,
                          argument_index);
    }
    if (require_positive && value == 0) {
        return make_error(RuntimeOptionErrorCode::value_out_of_domain, option, text,
                          argument_index);
    }
    return value;
}

using CaptureListResult = std::variant<std::vector<std::uint64_t>, RuntimeOptionError>;

[[nodiscard]] CaptureListResult parse_capture_list(const std::string_view text,
                                                   const std::size_t argument_index) {
    constexpr std::string_view option = "--capture-at";
    if (text.empty()) {
        return make_error(RuntimeOptionErrorCode::empty_value, option, text, argument_index);
    }
    if (text.front() == ',' || text.back() == ',' || text.find(",,") != std::string_view::npos) {
        return make_error(RuntimeOptionErrorCode::malformed_list, option, text, argument_index);
    }

    std::vector<std::uint64_t> frames;
    std::size_t begin = 0;
    while (begin < text.size()) {
        const std::size_t comma = text.find(',', begin);
        const std::size_t end = comma == std::string_view::npos ? text.size() : comma;
        const std::string_view element = text.substr(begin, end - begin);
        auto parsed = parse_unsigned<std::uint64_t>(element, option, argument_index, true);
        if (const auto *error = std::get_if<RuntimeOptionError>(&parsed)) {
            return *error;
        }
        frames.push_back(std::get<std::uint64_t>(parsed));
        if (comma == std::string_view::npos) {
            break;
        }
        begin = comma + 1;
    }
    return frames;
}

[[nodiscard]] const char *error_reason(const RuntimeOptionErrorCode code) {
    switch (code) {
    case RuntimeOptionErrorCode::missing_value:
        return "falta un valor";
    case RuntimeOptionErrorCode::empty_value:
        return "el valor esta vacio";
    case RuntimeOptionErrorCode::invalid_sign:
        return "el signo no es valido";
    case RuntimeOptionErrorCode::invalid_integer:
        return "el valor no es un entero decimal";
    case RuntimeOptionErrorCode::integer_overflow:
        return "el entero excede el rango admitido";
    case RuntimeOptionErrorCode::trailing_characters:
        return "hay texto residual despues del entero";
    case RuntimeOptionErrorCode::value_out_of_domain:
        return "el valor esta fuera del dominio admitido";
    case RuntimeOptionErrorCode::malformed_list:
        return "la lista esta malformada";
    case RuntimeOptionErrorCode::malformed_core_option:
        return "se esperaba clave=valor con una clave no vacia";
    case RuntimeOptionErrorCode::provider_conflict:
        return "--provider tessera no carga un core libretro; quite --core";
    case RuntimeOptionErrorCode::unknown_option:
        return "opcion desconocida";
    }
    return "el valor no es valido";
}

} // namespace

RuntimeOptionsParseResult::RuntimeOptionsParseResult(RuntimeOptions options)
    : result_(std::move(options)) {}

RuntimeOptionsParseResult::RuntimeOptionsParseResult(RuntimeOptionError error)
    : result_(std::move(error)) {}

RuntimeOptions *RuntimeOptionsParseResult::options() noexcept {
    return std::get_if<RuntimeOptions>(&result_);
}

const RuntimeOptions *RuntimeOptionsParseResult::options() const noexcept {
    return std::get_if<RuntimeOptions>(&result_);
}

const RuntimeOptionError *RuntimeOptionsParseResult::error() const noexcept {
    return std::get_if<RuntimeOptionError>(&result_);
}

RuntimeOptionsParseResult RuntimeOptions::parse(const int argc, char *const argv[]) {
    RuntimeOptions options;
    std::vector<std::string> positional;

    for (int index = 1; index < argc; ++index) {
        const std::string_view argument =
            argv[index] != nullptr ? std::string_view{argv[index]} : std::string_view{};

        const auto next_value = [&](const std::string_view option) -> ValueResult {
            if (index + 1 >= argc) {
                return make_error(RuntimeOptionErrorCode::missing_value, option, {},
                                  static_cast<std::size_t>(index));
            }
            const std::string_view candidate =
                argv[index + 1] != nullptr ? std::string_view{argv[index + 1]} : std::string_view{};
            if (candidate.starts_with("--")) {
                return make_error(RuntimeOptionErrorCode::missing_value, option, {},
                                  static_cast<std::size_t>(index));
            }
            ++index;
            return candidate;
        };

        const auto read_string =
            [&](const std::string_view option,
                std::string &destination) -> std::optional<RuntimeOptionError> {
            auto value = next_value(option);
            if (const auto *error = std::get_if<RuntimeOptionError>(&value)) {
                return *error;
            }
            destination = std::get<std::string_view>(value);
            return std::nullopt;
        };

        if (argument == "--provider") {
            if (auto error = read_string(argument, options.provider)) {
                return RuntimeOptionsParseResult{std::move(*error)};
            }
            if (options.provider != "libretro" && options.provider != "tessera") {
                return RuntimeOptionsParseResult{
                    make_error(RuntimeOptionErrorCode::value_out_of_domain, argument,
                               options.provider, static_cast<std::size_t>(index))};
            }
        } else if (argument == "--native-trace") {
            if (auto error = read_string(argument, options.native_trace_path)) {
                return RuntimeOptionsParseResult{std::move(*error)};
            }
            if (options.native_trace_path.empty()) {
                return RuntimeOptionsParseResult{make_error(RuntimeOptionErrorCode::empty_value,
                                                            argument, {},
                                                            static_cast<std::size_t>(index))};
            }
        } else if (argument == "--native-visible") {
            options.native_visible = true;
        } else if (argument == "--native-audio-device") {
            options.native_audio_device = true;
        } else if (argument == "--native-gpu-probe") {
            options.native_gpu_probe = true;
        } else if (argument == "--native-peripheral") {
            std::string spec;
            if (auto error = read_string(argument, spec))
                return RuntimeOptionsParseResult{std::move(*error)};
            const auto colon = spec.find(':');
            if (colon != 1 || (spec[0] != '0' && spec[0] != '1')) {
                return RuntimeOptionsParseResult{make_error(
                    RuntimeOptionErrorCode::value_out_of_domain, argument, spec,
                    static_cast<std::size_t>(index))};
            }
            const unsigned port = static_cast<unsigned>(spec[0] - '0');
            const std::string_view kind = std::string_view(spec).substr(2);
            std::uint64_t code = 0;
            if (kind == "three_button")
                code = 0;
            else if (kind == "six_button")
                code = 1;
            else if (kind == "team_player")
                code = 2;
            else if (kind == "four_way_play")
                code = 3;
            else if (kind == "mega_mouse")
                code = 4;
            else if (kind == "menacer")
                code = 5;
            else if (kind == "justifier")
                code = 6;
            else {
                return RuntimeOptionsParseResult{make_error(
                    RuntimeOptionErrorCode::value_out_of_domain, argument, spec,
                    static_cast<std::size_t>(index))};
            }
            options.native_peripherals[port] = code;
        } else if (argument == "--native-overclock") {
            std::string raw;
            if (auto error = read_string(argument, raw))
                return RuntimeOptionsParseResult{std::move(*error)};
            const auto parsed =
                parse_unsigned<std::uint32_t>(raw, argument, static_cast<std::size_t>(index));
            if (std::holds_alternative<RuntimeOptionError>(parsed))
                return RuntimeOptionsParseResult{std::get<RuntimeOptionError>(parsed)};
            const auto pct = std::get<std::uint32_t>(parsed);
            if (pct < 100 || pct > 400) {
                return RuntimeOptionsParseResult{make_error(
                    RuntimeOptionErrorCode::value_out_of_domain, argument, raw,
                    static_cast<std::size_t>(index))};
            }
            options.native_overclock_pct = pct;
        } else if (argument == "--native-ym") {
            std::string raw;
            if (auto error = read_string(argument, raw))
                return RuntimeOptionsParseResult{std::move(*error)};
            if (raw == "ym2612")
                options.native_ym_variant = 0;
            else if (raw == "ym3438")
                options.native_ym_variant = 1;
            else {
                return RuntimeOptionsParseResult{make_error(
                    RuntimeOptionErrorCode::value_out_of_domain, argument, raw,
                    static_cast<std::size_t>(index))};
            }
        } else if (argument == "--audio-eq-low" || argument == "--audio-eq-mid" ||
                   argument == "--audio-eq-high") {
            std::string raw;
            if (auto error = read_string(argument, raw))
                return RuntimeOptionsParseResult{std::move(*error)};
            char *end = nullptr;
            const double db = std::strtod(raw.c_str(), &end);
            if (end == raw.c_str() || *end != '\0' || !std::isfinite(db) || db < -12.0 ||
                db > 12.0) {
                return RuntimeOptionsParseResult{make_error(
                    RuntimeOptionErrorCode::value_out_of_domain, argument, raw,
                    static_cast<std::size_t>(index))};
            }
            if (argument == "--audio-eq-low")
                options.audio_eq_low_db = db;
            else if (argument == "--audio-eq-mid")
                options.audio_eq_mid_db = db;
            else
                options.audio_eq_high_db = db;
        } else if (argument == "--core") {
            if (auto error = read_string(argument, options.core_path)) {
                return RuntimeOptionsParseResult{std::move(*error)};
            }
        } else if (argument == "--rom") {
            if (auto error = read_string(argument, options.rom_path)) {
                return RuntimeOptionsParseResult{std::move(*error)};
            }
        } else if (argument == "--rom-revision" || argument == "--pack-revision") {
            auto &revision =
                argument == "--rom-revision" ? options.rom_revision : options.pack_revision;
            if (auto error = read_string(argument, revision)) {
                return RuntimeOptionsParseResult{std::move(*error)};
            }
            if (revision.empty()) {
                return RuntimeOptionsParseResult{make_error(RuntimeOptionErrorCode::empty_value,
                                                            argument, {},
                                                            static_cast<std::size_t>(index))};
            }
        } else if (argument == "--pack") {
            if (auto error = read_string(argument, options.pack_path)) {
                return RuntimeOptionsParseResult{std::move(*error)};
            }
            if (options.pack_path.empty()) {
                return RuntimeOptionsParseResult{make_error(RuntimeOptionErrorCode::empty_value,
                                                            argument, {},
                                                            static_cast<std::size_t>(index))};
            }
        } else if (argument == "--trust-registry") {
            if (auto error = read_string(argument, options.trust_registry_path)) {
                return RuntimeOptionsParseResult{std::move(*error)};
            }
            if (options.trust_registry_path.empty()) {
                return RuntimeOptionsParseResult{make_error(RuntimeOptionErrorCode::empty_value,
                                                            argument, {},
                                                            static_cast<std::size_t>(index))};
            }
        } else if (argument == "--patch") {
            if (auto error = read_string(argument, options.patch_path)) {
                return RuntimeOptionsParseResult{std::move(*error)};
            }
        } else if (argument == "--profile") {
            if (auto error = read_string(argument, options.profile)) {
                return RuntimeOptionsParseResult{std::move(*error)};
            }
        } else if (argument == "--saves-dir") {
            if (auto error = read_string(argument, options.saves_directory)) {
                return RuntimeOptionsParseResult{std::move(*error)};
            }
        } else if (argument == "--load-state") {
            if (auto error = read_string(argument, options.load_state)) {
                return RuntimeOptionsParseResult{std::move(*error)};
            }
        } else if (argument == "--input-map") {
            if (auto error = read_string(argument, options.input_map_path)) {
                return RuntimeOptionsParseResult{std::move(*error)};
            }
            if (options.input_map_path.empty()) {
                return RuntimeOptionsParseResult{make_error(RuntimeOptionErrorCode::empty_value,
                                                            argument, {},
                                                            static_cast<std::size_t>(index))};
            }
        } else if (argument == "--input-script" || argument == "--frame-log") {
            std::string &target =
                argument == "--input-script" ? options.input_script_path : options.frame_log_path;
            if (auto error = read_string(argument, target)) {
                return RuntimeOptionsParseResult{std::move(*error)};
            }
            if (target.empty()) {
                return RuntimeOptionsParseResult{make_error(RuntimeOptionErrorCode::empty_value,
                                                            argument, {},
                                                            static_cast<std::size_t>(index))};
            }
        } else if (argument == "--accent-color" || argument == "--accent-text") {
            std::string color;
            if (auto error = read_string(argument, color)) {
                return RuntimeOptionsParseResult{std::move(*error)};
            }
            const auto rgb = ayther::parse_hex_rgb(color);
            if (!rgb) {
                return RuntimeOptionsParseResult{
                    make_error(color.empty() ? RuntimeOptionErrorCode::empty_value
                                             : RuntimeOptionErrorCode::value_out_of_domain,
                               argument, color, static_cast<std::size_t>(index))};
            }
            (argument == "--accent-color" ? options.pause_dialog.accent_rgb
                                          : options.pause_dialog.accent_text_rgb) = *rgb;
        } else if (argument == "--title" || argument == "--exit-button-text") {
            std::string &target = argument == "--title" ? options.pause_dialog.title
                                                        : options.pause_dialog.exit_button_text;
            if (auto error = read_string(argument, target)) {
                return RuntimeOptionsParseResult{std::move(*error)};
            }
            if (target.empty()) {
                return RuntimeOptionsParseResult{make_error(RuntimeOptionErrorCode::empty_value,
                                                            argument, {},
                                                            static_cast<std::size_t>(index))};
            }
        } else if (argument == "--rom-crc32") {
            if (auto error = read_string(argument, options.rom_crc32)) {
                return RuntimeOptionsParseResult{std::move(*error)};
            }
        } else if (argument == "--output") {
            if (auto error = read_string(argument, options.output)) {
                return RuntimeOptionsParseResult{std::move(*error)};
            }
        } else if (argument == "--manifest") {
            if (auto error = read_string(argument, options.manifest_path)) {
                return RuntimeOptionsParseResult{std::move(*error)};
            }
        } else if (argument == "--probe-core") {
            if (auto error = read_string(argument, options.probe_core)) {
                return RuntimeOptionsParseResult{std::move(*error)};
            }
        } else if (argument == "--probe-rom") {
            if (auto error = read_string(argument, options.probe_rom)) {
                return RuntimeOptionsParseResult{std::move(*error)};
            }
        } else if (argument == "--probe-pack") {
            if (auto error = read_string(argument, options.probe_pack)) {
                return RuntimeOptionsParseResult{std::move(*error)};
            }
        } else if (argument == "--qa-presentation") {
            if (auto error = read_string(argument, options.qa_presentation))
                return RuntimeOptionsParseResult{std::move(*error)};
            if (options.qa_presentation != "none" && options.qa_presentation != "visible")
                return RuntimeOptionsParseResult{RuntimeOptionError{
                    RuntimeOptionErrorCode::value_out_of_domain, std::string{argument},
                    options.qa_presentation, static_cast<std::size_t>(index)}};
        } else if (argument == "--qa-control-channel") {
            if (auto error = read_string(argument, options.qa_control_channel)) {
                return RuntimeOptionsParseResult{std::move(*error)};
            }
        } else if (argument == "--qa-data-channel") {
            if (auto error = read_string(argument, options.qa_data_channel)) {
                return RuntimeOptionsParseResult{std::move(*error)};
            }
        } else if (argument == "--qa-run-id") {
            if (auto error = read_string(argument, options.qa_run_id)) {
                return RuntimeOptionsParseResult{std::move(*error)};
            }
        } else if (argument == "--subsystems" || argument == "--mute-buses" ||
                   argument == "--play-protocol-version") {
            auto value = next_value(argument);
            if (const auto *error = std::get_if<RuntimeOptionError>(&value)) {
                return RuntimeOptionsParseResult{*error};
            }
            auto parsed = parse_unsigned<std::uint32_t>(std::get<std::string_view>(value), argument,
                                                        static_cast<std::size_t>(index));
            if (const auto *error = std::get_if<RuntimeOptionError>(&parsed)) {
                return RuntimeOptionsParseResult{*error};
            }
            if (argument == "--subsystems") {
                options.subsystems = std::get<std::uint32_t>(parsed);
            } else if (argument == "--mute-buses") {
                options.mute_buses = std::get<std::uint32_t>(parsed);
            } else {
                options.play_protocol_version = std::get<std::uint32_t>(parsed);
            }
        } else if (argument == "--native-input-mask") {
            auto value = next_value(argument);
            if (const auto *error = std::get_if<RuntimeOptionError>(&value))
                return RuntimeOptionsParseResult{*error};
            auto parsed = parse_unsigned<std::uint32_t>(std::get<std::string_view>(value), argument,
                                                        static_cast<std::size_t>(index));
            if (const auto *error = std::get_if<RuntimeOptionError>(&parsed))
                return RuntimeOptionsParseResult{*error};
            options.native_input_mask = std::get<std::uint32_t>(parsed);
            if (options.native_input_mask > 255U)
                return RuntimeOptionsParseResult{
                    make_error(RuntimeOptionErrorCode::value_out_of_domain, argument,
                               std::get<std::string_view>(value), static_cast<std::size_t>(index))};
        } else if (argument == "--native-deactivate-at" || argument == "--native-reactivate-at") {
            auto value = next_value(argument);
            if (const auto *error = std::get_if<RuntimeOptionError>(&value))
                return RuntimeOptionsParseResult{*error};
            auto parsed = parse_unsigned<std::uint64_t>(std::get<std::string_view>(value), argument,
                                                        static_cast<std::size_t>(index), true);
            if (const auto *error = std::get_if<RuntimeOptionError>(&parsed))
                return RuntimeOptionsParseResult{*error};
            if (argument == "--native-deactivate-at")
                options.native_deactivate_at = std::get<std::uint64_t>(parsed);
            else
                options.native_reactivate_at = std::get<std::uint64_t>(parsed);
        } else if (argument == "--qa-take-position") {
            auto value = next_value(argument);
            if (const auto *error = std::get_if<RuntimeOptionError>(&value)) {
                return RuntimeOptionsParseResult{*error};
            }
            auto parsed = parse_unsigned<std::uint32_t>(std::get<std::string_view>(value), argument,
                                                        static_cast<std::size_t>(index));
            if (const auto *error = std::get_if<RuntimeOptionError>(&parsed)) {
                return RuntimeOptionsParseResult{*error};
            }
            options.qa_take_position = std::get<std::uint32_t>(parsed);
        } else if (argument == "--qa-last-take") {
            options.qa_last_take = true;
        } else if (argument == "--qa-close-at-end") {
            options.qa_close_at_end = true;
        } else if (argument == "--frames") {
            auto value = next_value(argument);
            if (const auto *error = std::get_if<RuntimeOptionError>(&value)) {
                return RuntimeOptionsParseResult{*error};
            }
            auto parsed = parse_unsigned<std::uint64_t>(std::get<std::string_view>(value), argument,
                                                        static_cast<std::size_t>(index));
            if (const auto *error = std::get_if<RuntimeOptionError>(&parsed)) {
                return RuntimeOptionsParseResult{*error};
            }
            options.frames_limit = std::get<std::uint64_t>(parsed);
        } else if (argument == "--capture-at") {
            auto value = next_value(argument);
            if (const auto *error = std::get_if<RuntimeOptionError>(&value)) {
                return RuntimeOptionsParseResult{*error};
            }
            auto parsed = parse_capture_list(std::get<std::string_view>(value),
                                             static_cast<std::size_t>(index));
            if (const auto *error = std::get_if<RuntimeOptionError>(&parsed)) {
                return RuntimeOptionsParseResult{*error};
            }
            auto &frames = std::get<std::vector<std::uint64_t>>(parsed);
            options.capture_at.insert(options.capture_at.end(), frames.begin(), frames.end());
        } else if (argument == "--core-option") {
            auto value = next_value(argument);
            if (const auto *error = std::get_if<RuntimeOptionError>(&value)) {
                return RuntimeOptionsParseResult{*error};
            }
            const std::string_view core_option = std::get<std::string_view>(value);
            const std::size_t equals = core_option.find('=');
            if (equals == std::string_view::npos || equals == 0) {
                return RuntimeOptionsParseResult{
                    make_error(RuntimeOptionErrorCode::malformed_core_option, argument, core_option,
                               static_cast<std::size_t>(index))};
            }
            options.core_options.emplace_back(core_option.substr(0, equals),
                                              core_option.substr(equals + 1));
        } else if (argument == "--no-shaders") {
            options.shaders = false;
        } else if (argument == "--shaders") {
            options.shaders = true;
        } else if (argument == "--crash-test") {
            options.crash_test = true;
        } else if (argument == "--hd-compose") {
            options.hd_compose = true;
        } else if (argument == "--qa-capabilities") {
            options.qa_capabilities = true;
        } else if (argument == "--qa-session") {
            options.qa_session = true;
        } else if (argument.starts_with("--")) {
            return RuntimeOptionsParseResult{make_error(RuntimeOptionErrorCode::unknown_option,
                                                        argument, {},
                                                        static_cast<std::size_t>(index))};
        } else {
            positional.emplace_back(argument);
        }
    }

    if (options.provider == "tessera" && !options.core_path.empty()) {
        return RuntimeOptionsParseResult{make_error(RuntimeOptionErrorCode::provider_conflict,
                                                    "--core", options.core_path,
                                                    static_cast<std::size_t>(argc))};
    }
    if (options.provider == "tessera") {
        // The native provider has no core: a single positional is the ROM.
        if (options.rom_path.empty() && !positional.empty()) {
            options.rom_path = positional[0];
        }
    } else if (options.core_path.empty() && !positional.empty()) {
        options.core_path = positional[0];
    }
    if (options.provider != "tessera" && options.rom_path.empty() && positional.size() >= 2) {
        options.rom_path = positional[1];
    }
    if (options.provider != "tessera" &&
        (!options.native_trace_path.empty() || options.native_visible || options.native_gpu_probe ||
         options.native_audio_device || options.native_input_mask != 0 ||
         options.native_deactivate_at != 0 || options.native_reactivate_at != 0)) {
        return RuntimeOptionsParseResult{make_error(RuntimeOptionErrorCode::value_out_of_domain,
                                                    "--provider", options.provider,
                                                    static_cast<std::size_t>(argc))};
    }
    return RuntimeOptionsParseResult{std::move(options)};
}

std::string describe(const RuntimeOptionError &error) {
    std::string message = error.option;
    message += ": ";
    message += error_reason(error.code);
    if (!error.value.empty()) {
        message += " ('";
        message += error.value;
        message += "')";
    }
    return message;
}

} // namespace ayther::runtime
