// Spec 002: RF-1.1, RF-1.2, RF-1.3, RF-1.4 and RF-1.5 (contracts.md C5).
#include "check_execution.h"
#include "check_option_descriptors.h"
#include "check_options.h"
#include "compare_model.h"
#include "effective_values.h"
#include "pad_timeline.h"
#include "request_preflight.h"

#include <algorithm>
#include <array>
#include <string>
#include <string_view>
#include <vector>

namespace qa = ayther::minos;

namespace {

std::vector<std::string_view> views(const std::vector<std::string> &values) {
    std::vector<std::string_view> result;
    result.reserve(values.size());
    for (const auto &value : values)
        result.emplace_back(value);
    return result;
}

std::vector<std::string> valid_arguments() {
    return {"--runtime",    "runtime.exe",      "--rom",
            "game.md",      "--core",           "core.dll",
            "--reference",  "reference.toml",   "--play-manifest",
            "play.toml",    "--pack",           "pack.ay",
            "--take",       "main.ayr",         "--take",
            "extra.arp",    "--output",         "evidence",
            "--request-id", "request-1",        "--language",
            "en",           "--trust-registry", "trust.toml"};
}

// The smallest admissible request (RF-1.1): runtime, ROM, one take and output.
std::vector<std::string> minimal_arguments() {
    return {"--runtime", "runtime.exe", "--rom",    "game.md",
            "--take",    "main.ayr",    "--output", "evidence"};
}

std::vector<std::string> without(std::vector<std::string> arguments, std::string_view option) {
    for (auto iterator = arguments.begin(); iterator != arguments.end();) {
        if (*iterator == option)
            iterator = arguments.erase(iterator, iterator + 2);
        else
            ++iterator;
    }
    return arguments;
}

bool has_error(const std::vector<std::string> &arguments, qa::CheckOptionErrorCode code,
               std::string_view option) {
    const auto argument_views = views(arguments);
    const auto result = qa::parse_check_options(argument_views);
    const auto *error = result.error();
    return error != nullptr && error->code == code && error->option == option;
}

const qa::CheckOptions *parsed(const std::vector<std::string> &arguments,
                               qa::CheckOptionsParseResult &storage) {
    storage = qa::parse_check_options(views(arguments));
    return storage.options();
}

bool test_valid() {
    auto storage = qa::parse_check_options({});
    const auto *options = parsed(valid_arguments(), storage);
    return options != nullptr && options->runtime == "runtime.exe" && options->rom == "game.md" &&
           options->core == "core.dll" && options->reference == "reference.toml" &&
           options->play_manifest == "play.toml" && options->pack == "pack.ay" &&
           options->takes == std::vector<std::string>{"main.ayr", "extra.arp"} &&
           options->output == "evidence" && options->request_id == "request-1" &&
           options->language == "en" && options->trust_registry == "trust.toml" &&
           options->pack_mode == "hd";
}

// RF-1.1, RF-1.3: the pack, the reference and the Play manifest are optional.
bool test_minimal_request() {
    auto storage = qa::parse_check_options({});
    const auto *options = parsed(minimal_arguments(), storage);
    return options != nullptr && options->pack.empty() && options->reference.empty() &&
           options->play_manifest.empty() && options->core.empty() &&
           options->takes == std::vector<std::string>{"main.ayr"};
}

// RF-1.1, RF-1.2: runtime, ROM and output are required; an empty value is never accepted.
bool test_required_options() {
    constexpr std::array required{"--runtime", "--rom", "--output"};
    for (const std::string_view missing : required) {
        if (!has_error(without(minimal_arguments(), missing),
                       qa::CheckOptionErrorCode::missing_required_option, missing))
            return false;
        auto arguments = minimal_arguments();
        const auto iterator = std::find(arguments.begin(), arguments.end(), missing);
        if (iterator == arguments.end())
            return false;
        *(iterator + 1) = "";
        if (!has_error(arguments, qa::CheckOptionErrorCode::empty_value, missing))
            return false;
    }
    for (const std::string_view optional : {"--core", "--pack", "--reference", "--play-manifest"}) {
        auto arguments = valid_arguments();
        const auto iterator = std::find(arguments.begin(), arguments.end(), optional);
        if (iterator == arguments.end())
            return false;
        *(iterator + 1) = "";
        if (!has_error(arguments, qa::CheckOptionErrorCode::empty_value, optional))
            return false;
    }
    return true;
}

// Spec 006 (RF-1.1, RF-1.2): a take or a pad timeline is required; either suffices, both
// are kept in their own order, and an empty value is never accepted.
bool test_required_material() {
    if (!has_error(without(minimal_arguments(), "--take"),
                   qa::CheckOptionErrorCode::missing_required_material, "--take"))
        return false;
    auto empty_take = minimal_arguments();
    *(std::find(empty_take.begin(), empty_take.end(), "--take") + 1) = "";
    if (!has_error(empty_take, qa::CheckOptionErrorCode::empty_value, "--take"))
        return false;
    auto timeline_only = without(minimal_arguments(), "--take");
    timeline_only.insert(timeline_only.end(), {"--timeline", "boot.timeline"});
    auto storage = qa::parse_check_options({});
    const auto *options = parsed(timeline_only, storage);
    if (options == nullptr || !options->takes.empty() ||
        options->timelines != std::vector<std::string>{"boot.timeline"})
        return false;
    auto both = minimal_arguments();
    both.insert(both.end(), {"--timeline", "b.timeline", "--timeline", "a.timeline"});
    const auto *mixed = parsed(both, storage);
    if (mixed == nullptr || mixed->takes != std::vector<std::string>{"main.ayr"} ||
        mixed->timelines != std::vector<std::string>{"b.timeline", "a.timeline"})
        return false;
    auto too_many = without(minimal_arguments(), "--take");
    for (std::size_t index = 0; index <= qa::max_check_takes; ++index)
        too_many.insert(too_many.end(), {"--timeline", "t.timeline"});
    return has_error(too_many, qa::CheckOptionErrorCode::too_many_values, "--timeline");
}

// RF-1.4: repeated takes are kept in order.
bool test_repeated_takes() {
    auto arguments = minimal_arguments();
    arguments.insert(arguments.end(), {"--take", "other.ayr", "--take", "main.ayr"});
    auto storage = qa::parse_check_options({});
    const auto *options = parsed(arguments, storage);
    return options != nullptr &&
           options->takes == std::vector<std::string>{"main.ayr", "other.ayr", "main.ayr"};
}

// RF-1.5: the conditions that used to arrive only through the manifest are options.
bool test_conditions() {
    auto arguments = minimal_arguments();
    arguments.insert(arguments.end(),
                     {"--profile", "full", "--subsystems", "7", "--mute-buses", "4294967295",
                      "--video-output", "lcd", "--patch", "patch.ips", "--shaders", "off",
                      "--core-option", "no_sprite_limit=enabled", "--core-option", "region=us"});
    auto storage = qa::parse_check_options({});
    const auto *options = parsed(arguments, storage);
    if (options == nullptr || options->profile != "full" || options->subsystems != "7" ||
        options->mute_buses != "4294967295" || options->video_output != "lcd" ||
        options->patch != "patch.ips" || options->shaders != "off" ||
        options->core_options != std::vector<std::string>{"no_sprite_limit=enabled", "region=us"})
        return false;

    auto too_large = minimal_arguments();
    too_large.insert(too_large.end(), {"--subsystems", "4294967296"});
    auto not_number = minimal_arguments();
    not_number.insert(not_number.end(), {"--mute-buses", "4x"});
    auto shaders = minimal_arguments();
    shaders.insert(shaders.end(), {"--shaders", "maybe"});
    auto core_option = minimal_arguments();
    core_option.insert(core_option.end(), {"--core-option", "=value"});
    auto no_equals = minimal_arguments();
    no_equals.insert(no_equals.end(), {"--core-option", "flag"});
    return has_error(too_large, qa::CheckOptionErrorCode::invalid_unsigned_value, "--subsystems") &&
           has_error(not_number, qa::CheckOptionErrorCode::invalid_unsigned_value,
                     "--mute-buses") &&
           has_error(shaders, qa::CheckOptionErrorCode::unsupported_shaders, "--shaders") &&
           has_error(core_option, qa::CheckOptionErrorCode::malformed_core_option,
                     "--core-option") &&
           has_error(no_equals, qa::CheckOptionErrorCode::malformed_core_option, "--core-option");
}

bool test_malformed() {
    auto missing_value = valid_arguments();
    const auto pack = std::find(missing_value.begin(), missing_value.end(), "--pack");
    missing_value.erase(pack + 1);
    if (!has_error(missing_value, qa::CheckOptionErrorCode::missing_value, "--pack"))
        return false;

    auto duplicate = valid_arguments();
    duplicate.insert(duplicate.end(), {"--runtime", "other.exe"});
    if (!has_error(duplicate, qa::CheckOptionErrorCode::duplicate_option, "--runtime"))
        return false;
    auto duplicate_rom = valid_arguments();
    duplicate_rom.insert(duplicate_rom.end(), {"--rom", "other.md"});
    if (!has_error(duplicate_rom, qa::CheckOptionErrorCode::duplicate_option, "--rom"))
        return false;

    auto unknown = valid_arguments();
    unknown.insert(unknown.end(), {"--mystery", "value"});
    if (!has_error(unknown, qa::CheckOptionErrorCode::unknown_option, "--mystery"))
        return false;

    auto unsupported_language = valid_arguments();
    const auto language =
        std::find(unsupported_language.begin(), unsupported_language.end(), "--language");
    if (language == unsupported_language.end())
        return false;
    *(language + 1) = "fr";
    return has_error(unsupported_language, qa::CheckOptionErrorCode::unsupported_language,
                     "--language");
}

bool test_original_audio_mode() {
    auto arguments = valid_arguments();
    arguments.insert(arguments.end(), {"--pack-mode", "original"});
    const auto parsed_original = qa::parse_check_options(views(arguments));
    if (!parsed_original.options() || parsed_original.options()->pack_mode != "original")
        return false;
    arguments.back() = "invalid";
    const auto rejected = qa::parse_check_options(views(arguments));
    return rejected.error() != nullptr &&
           rejected.error()->code == qa::CheckOptionErrorCode::unsupported_pack_mode;
}

bool test_presentation() {
    auto arguments = valid_arguments();
    arguments.insert(arguments.end(), {"--presentation", "visible"});
    const auto visible = qa::parse_check_options(views(arguments));
    if (!visible.options() || visible.options()->presentation != "visible")
        return false;
    auto duplicate = arguments;
    duplicate.insert(duplicate.end(), {"--presentation", "none"});
    if (!has_error(duplicate, qa::CheckOptionErrorCode::duplicate_option, "--presentation"))
        return false;
    arguments.back() = "invalid";
    return qa::parse_check_options(views(arguments)).error() != nullptr;
}

// Spec 006 (RF-7.3): --at-end takes inspect (default) or close.
bool test_at_end() {
    auto arguments = valid_arguments();
    const auto defaulted = qa::parse_check_options(views(arguments));
    if (!defaulted.options() || defaulted.options()->at_end != "inspect")
        return false;
    arguments.insert(arguments.end(), {"--at-end", "close"});
    const auto closing = qa::parse_check_options(views(arguments));
    if (!closing.options() || closing.options()->at_end != "close")
        return false;
    arguments.back() = "later";
    return has_error(arguments, qa::CheckOptionErrorCode::unsupported_at_end, "--at-end");
}

bool test_compare_options_and_form_validation() {
    const auto desc_json = qa::format_describe_json();
    if (desc_json.find("\"id\":\"compare\"") == std::string::npos ||
        desc_json.find("\"id\":\"b_core\"") == std::string::npos ||
        desc_json.find("\"side\":\"b\"") == std::string::npos ||
        desc_json.find("\"id\":\"tolerance_hd\"") == std::string::npos ||
        desc_json.find("\"id\":\"tolerance_audio\"") == std::string::npos ||
        desc_json.find("\"id\":\"blocking_axes\"") == std::string::npos) {
        return false;
    }

    const auto ok_parsed = qa::parse_check_options(
        views({"--runtime", "rt.exe", "--rom", "game.md", "--take", "take.arp", "--output", "out",
               "--request-id", "req-1", "--compare", "--b-provider", "tessera", "--tolerance-hd",
               "4", "--tolerance-audio", "1", "--blocking-axes", "inputs,hd,video"}));
    if (ok_parsed.options() == nullptr || !ok_parsed.options()->compare ||
        ok_parsed.options()->b_provider != "tessera" || ok_parsed.options()->tolerance_hd != "4") {
        return false;
    }

    const auto no_compare_form = qa::validate_form(
        views({"--runtime", "rt.exe", "--rom", "game.md", "--take", "take.arp", "--output", "out",
               "--request-id", "req-1", "--b-core", "gpgx.dll"}));
    if (no_compare_form.ok() || std::none_of(no_compare_form.issues.begin(),
                                             no_compare_form.issues.end(), [](const auto &issue) {
                                                 return issue.field == "--b-core" &&
                                                        issue.code == "compare_required";
                                             })) {
        return false;
    }

    const auto bad_tol_form = qa::validate_form(
        views({"--runtime", "rt.exe", "--rom", "game.md", "--take", "take.arp", "--output", "out",
               "--request-id", "req-1", "--tolerance-hd", "601"}));
    if (bad_tol_form.ok() ||
        std::none_of(bad_tol_form.issues.begin(), bad_tol_form.issues.end(), [](const auto &issue) {
            return issue.field == "--tolerance-hd" && issue.code == "tolerance_out_of_range";
        })) {
        return false;
    }

    // MD-502: compare_model config digest sensitivity and blocking axes parsing.
    const std::vector<std::string> opts_a{"opt=1"};
    const std::vector<std::string> opts_b{"opt=2"};
    const auto d_a = qa::compute_core_config_digest(
        opts_a, std::nullopt, std::nullopt, std::nullopt, std::nullopt, std::nullopt, std::nullopt);
    const auto d_b = qa::compute_core_config_digest(
        opts_b, std::nullopt, std::nullopt, std::nullopt, std::nullopt, std::nullopt, std::nullopt);
    if (d_a == d_b)
        return false;
    const auto axes = qa::parse_blocking_axes_list("inputs,hd,video");
    if (!axes.has_value() || axes->size() != 3U)
        return false;

    // MD-503: CompiledTimeline roundtrip and 50 vs 50.1 fps single compilation.
    const auto parsed_tl = qa::parse_pad_timeline("start power_on\nwait 1s\npress a 2f\n");
    if (parsed_tl.error != qa::TimelineParseError::none)
        return false;
    const auto comp_50 = qa::compile_pad_timeline(parsed_tl.timeline, 50.0);
    if (comp_50.error != qa::TimelineCompileError::none || comp_50.compiled.frames != 52U)
        return false;
    auto enc = qa::encode_compiled_timeline(comp_50.compiled);
    const auto dec = qa::decode_compiled_timeline(enc);
    if (!dec.has_value() || dec->frames != comp_50.compiled.frames ||
        dec->buttons != comp_50.compiled.buttons || dec->spans != comp_50.compiled.spans)
        return false;
    enc.pop_back();
    if (qa::decode_compiled_timeline(enc).has_value())
        return false;

    // MD-506 (T-CMP-7): default tolerances recorded as 2, 2, inputs,hd,audio in EffectiveRequest.
    const auto cmp_opts = qa::parse_check_options(
        views({"--runtime", "rt.exe", "--rom", "game.md", "--core", "a.dll", "--take", "t.arp",
               "--output", "out", "--request-id", "req-cmp", "--compare", "--b-core", "b.dll"}));
    if (cmp_opts.options() == nullptr)
        return false;
    const auto eff = qa::resolve_effective_request(*cmp_opts.options(), qa::ConditionSources{});
    const auto *eff_req = std::get_if<qa::EffectiveRequest>(&eff);
    if (eff_req == nullptr)
        return false;
    const auto *tol_hd = qa::find_effective_value(*eff_req, "tolerance_hd");
    const auto *tol_au = qa::find_effective_value(*eff_req, "tolerance_audio");
    const auto *blk = qa::find_effective_value(*eff_req, "blocking_axes");
    if (tol_hd == nullptr || tol_hd->value != "2" || tol_au == nullptr || tol_au->value != "2" ||
        blk == nullptr || blk->value != "inputs,hd,audio") {
        return false;
    }

    // MD-513 (T-CMP-9): only the last execution receives --qa-last-take and --qa-close-at-end.
    auto eff_close = *eff_req;
    eff_close.at_end = "close";
    const auto args_non_last =
        qa::runtime_replay_arguments(eff_close, "ctrl", "data", "run-a", 0U, false);
    const auto args_last =
        qa::runtime_replay_arguments(eff_close, "ctrl", "data", "run-b", 0U, true);
    const bool non_last_has_last = std::find(args_non_last.begin(), args_non_last.end(),
                                             L"--qa-last-take") != args_non_last.end();
    const bool non_last_has_close = std::find(args_non_last.begin(), args_non_last.end(),
                                              L"--qa-close-at-end") != args_non_last.end();
    const bool last_has_last =
        std::find(args_last.begin(), args_last.end(), L"--qa-last-take") != args_last.end();
    const bool last_has_close =
        std::find(args_last.begin(), args_last.end(), L"--qa-close-at-end") != args_last.end();
    if (non_last_has_last || non_last_has_close || !last_has_last || !last_has_close) {
        return false;
    }
    return true;
}

} // namespace

int main() {
    return test_valid() && test_minimal_request() && test_required_options() &&
                   test_required_material() && test_repeated_takes() && test_conditions() &&
                   test_malformed() && test_original_audio_mode() && test_presentation() &&
                   test_at_end() && test_compare_options_and_form_validation()
               ? 0
               : 1;
}
