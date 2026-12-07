#include "check_option_descriptors.h"

#include "model_limits.h"

#include <algorithm>
#include <array>
#include <sstream>

namespace ayther::minos {

namespace {

constexpr std::array<std::string_view, 2> language_values{"es", "en"};
constexpr std::array<std::string_view, 2> presentation_values{"none", "visible"};
// Spec 006 (RF-7.3): what the window does after the natural end.
constexpr std::array<std::string_view, 2> at_end_values{"inspect", "close"};
constexpr std::array<std::string_view, 2> pack_mode_values{"hd", "original"};
constexpr std::array<std::string_view, 2> shaders_values{"on", "off"};
constexpr std::array<std::string_view, 2> provider_values{"libretro", "tessera"};
constexpr std::array<std::string_view, 1> dep_presentation{"presentation"};
constexpr std::array<std::string_view, 1> dep_pack{"pack"};
constexpr std::array<std::string_view, 1> dep_core{"core"};

using enum CheckOptionCategory;
constexpr std::array<std::string_view, 1> dep_compare{"compare"};

using enum CheckOptionCategory;
using enum CheckOptionKind;
using enum CheckOptionSide;
using enum ReferenceCorrespondence;
constexpr auto no_error = CheckOptionErrorCode::unknown_option;

// Order matters: required options are reported in this order and choices are
// validated in this order. The first options keep the reference order.
const std::array<CheckOptionDescriptor, 31> descriptors{{
    {"--provider",
     environment,
     choice,
     false,
     false,
     "libretro",
     provider_values,
     CheckOptionErrorCode::unsupported_provider,
     &CheckOptions::provider,
     nullptr,
     "provider",
     added,
     "012:RF-3.1",
     {},
     "provider",
     shared,
     {},
     "Execution provider (libretro or tessera)."},
    {"--runtime",
     environment,
     path,
     true,
     false,
     {},
     {},
     no_error,
     &CheckOptions::runtime,
     nullptr,
     "runtime",
     same,
     {},
     {},
     "runtime",
     shared,
     {},
     "Path to the AYTHER Runtime executable."},
    {"--rom",
     rom,
     path,
     true,
     false,
     {},
     {},
     no_error,
     &CheckOptions::rom,
     nullptr,
     "rom",
     added,
     "RF-1.1",
     {},
     "rom",
     shared,
     {},
     "Path to the ROM file to execute."},
    {"--core",
     environment,
     path,
     false,
     false,
     {},
     {},
     no_error,
     &CheckOptions::core,
     nullptr,
     "core",
     added,
     "RF-1.6",
     {},
     "core",
     shared,
     {},
     "Path to the Libretro core shared library."},
    {"--reference",
     auxiliary,
     path,
     false,
     false,
     {},
     {},
     no_error,
     &CheckOptions::reference,
     nullptr,
     "reference",
     changed,
     "RF-1.1",
     {},
     "reference",
     shared,
     {},
     "Path to the reference TOML file for fallback options."},
    {"--play-manifest",
     auxiliary,
     path,
     false,
     false,
     {},
     {},
     no_error,
     &CheckOptions::play_manifest,
     nullptr,
     "play_manifest",
     changed,
     "RF-1.1, RF-1.6",
     {},
     "play_manifest",
     shared,
     {},
     "Path to the Play session manifest TOML file."},
    {"--pack",
     pack,
     path,
     false,
     false,
     {},
     {},
     no_error,
     &CheckOptions::pack,
     nullptr,
     "pack",
     changed,
     "RF-1.3",
     {},
     "pack",
     shared,
     {},
     "Path to the HD .ay pack file (or 'none')."},
    {"--output",
     destination,
     path,
     true,
     false,
     {},
     {},
     no_error,
     &CheckOptions::output,
     nullptr,
     "output",
     same,
     {},
     {},
     "output",
     shared,
     {},
     "Output directory for Minos evidence and reports."},
    {"--request-id",
     destination,
     text,
     false,
     false,
     {},
     {},
     no_error,
     &CheckOptions::request_id,
     nullptr,
     "request_id",
     same,
     {},
     {},
     "request_id",
     shared,
     {},
     "Unique identifier for the check request."},
    {"--language",
     language,
     choice,
     false,
     false,
     "es",
     language_values,
     CheckOptionErrorCode::unsupported_language,
     &CheckOptions::language,
     nullptr,
     "language",
     same,
     {},
     {},
     "language",
     shared,
     {},
     "Language for localized diagnostic messages (es or en)."},
    {"--trust-registry",
     auxiliary,
     path,
     false,
     false,
     {},
     {},
     no_error,
     &CheckOptions::trust_registry,
     nullptr,
     "trust_registry",
     same,
     {},
     {},
     "trust_registry",
     shared,
     dep_pack,
     "Path to the TOML trust registry for signed packs."},
    {"--presentation",
     presentation,
     choice,
     false,
     false,
     "none",
     presentation_values,
     CheckOptionErrorCode::unsupported_presentation,
     &CheckOptions::presentation,
     nullptr,
     "presentation",
     same,
     {},
     {},
     "presentation",
     shared,
     {},
     "Presentation mode during replay (none or visible)."},
    // Spec 006 (RF-7.3): after the natural end the window stays paused for the post-end
    // inspection (`inspect`) or closes itself once the result is sent (`close`).
    {"--at-end",
     presentation,
     choice,
     false,
     false,
     "inspect",
     at_end_values,
     CheckOptionErrorCode::unsupported_at_end,
     &CheckOptions::at_end,
     nullptr,
     "at_end",
     added,
     "spec 006 RF-7.3",
     {},
     "at_end",
     shared,
     dep_presentation,
     "Window behavior after natural end in visible mode (inspect or close)."},
    {"--pack-mode",
     pack,
     choice,
     false,
     false,
     "hd",
     pack_mode_values,
     CheckOptionErrorCode::unsupported_pack_mode,
     &CheckOptions::pack_mode,
     nullptr,
     "pack_mode",
     same,
     {},
     {},
     "pack_mode",
     shared,
     dep_pack,
     "Pack execution mode (hd or original)."},
    {"--take",
     take,
     path,
     false,
     true,
     {},
     {},
     no_error,
     nullptr,
     &CheckOptions::takes,
     "takes",
     changed,
     "RF-1.2, RF-1.4; spec 006 RF-1.1",
     "material",
     "take",
     shared,
     {},
     "Path to a recorded take (.ayr or .arp) to replay."},
    // Spec 006 (RF-1.1, RF-1.2): a pad timeline drives the game instead of a take; at
    // least one take or one timeline is required.
    {"--timeline",
     take,
     path,
     false,
     true,
     {},
     {},
     no_error,
     nullptr,
     &CheckOptions::timelines,
     "timelines",
     added,
     "spec 006 RF-1.1, RF-1.2",
     "material",
     "timeline",
     shared,
     {},
     "Path to a pad timeline script (.timeline) to execute."},
    {"--profile",
     environment,
     text,
     false,
     false,
     {},
     {},
     no_error,
     &CheckOptions::profile,
     nullptr,
     "profile",
     added,
     "RF-1.5, RF-1.6",
     {},
     "profile",
     shared,
     dep_pack,
     "Pack profile name to activate."},
    {"--subsystems",
     environment,
     unsigned_integer,
     false,
     false,
     {},
     {},
     CheckOptionErrorCode::invalid_unsigned_value,
     &CheckOptions::subsystems,
     nullptr,
     "subsystems",
     added,
     "RF-1.5, RF-1.6",
     {},
     "subsystems",
     shared,
     {},
     "Bitmask of enabled audio subsystems."},
    {"--mute-buses",
     environment,
     unsigned_integer,
     false,
     false,
     {},
     {},
     CheckOptionErrorCode::invalid_unsigned_value,
     &CheckOptions::mute_buses,
     nullptr,
     "mute_buses",
     added,
     "RF-1.5, RF-1.6",
     {},
     "mute_buses",
     shared,
     {},
     "Bitmask of muted audio buses."},
    {"--video-output",
     environment,
     text,
     false,
     false,
     {},
     {},
     no_error,
     &CheckOptions::video_output,
     nullptr,
     "video_output",
     added,
     "RF-1.5, RF-1.6",
     {},
     "video_output",
     shared,
     {},
     "Video output profile identifier."},
    {"--patch",
     environment,
     path,
     false,
     false,
     {},
     {},
     no_error,
     &CheckOptions::patch,
     nullptr,
     "patch",
     added,
     "RF-1.5, RF-1.6",
     {},
     "patch",
     shared,
     {},
     "Path to a ROM patch file."},
    {"--shaders",
     environment,
     choice,
     false,
     false,
     {},
     shaders_values,
     CheckOptionErrorCode::unsupported_shaders,
     &CheckOptions::shaders,
     nullptr,
     "shaders",
     added,
     "RF-1.5, RF-1.6",
     {},
     "shaders",
     shared,
     {},
     "Enable or disable shaders (on or off)."},
    {"--core-option",
     environment,
     key_value,
     false,
     true,
     {},
     {},
     CheckOptionErrorCode::malformed_core_option,
     nullptr,
     &CheckOptions::core_options,
     "core_options",
     added,
     "RF-1.5, RF-1.6",
     {},
     "core_option",
     shared,
     dep_core,
     "Core option override in KEY=VALUE form."},
    {"--compare",
     environment,
     boolean_flag,
     false,
     false,
     {},
     {},
     no_error,
     nullptr,
     nullptr,
     "compare",
     added,
     "012:RF-5.1",
     {},
     "compare",
     shared,
     {},
     "Enable side-by-side comparison mode (activates side b).",
     &CheckOptions::compare},
    {"--b-runtime",
     environment,
     path,
     false,
     false,
     {},
     {},
     no_error,
     &CheckOptions::b_runtime,
     nullptr,
     "b_runtime",
     added,
     "012:RF-5.1",
     {},
     "b_runtime",
     b,
     dep_compare,
     "Path to the Runtime executable for side b (defaults to side a runtime)."},
    {"--b-provider",
     environment,
     choice,
     false,
     false,
     {},
     provider_values,
     CheckOptionErrorCode::unsupported_provider,
     &CheckOptions::b_provider,
     nullptr,
     "b_provider",
     added,
     "012:RF-5.1",
     {},
     "b_provider",
     b,
     dep_compare,
     "Execution provider for side b (libretro or tessera)."},
    {"--b-core",
     environment,
     path,
     false,
     false,
     {},
     {},
     no_error,
     &CheckOptions::b_core,
     nullptr,
     "b_core",
     added,
     "012:RF-5.1",
     {},
     "b_core",
     b,
     dep_compare,
     "Path to the Libretro core shared library for side b."},
    {"--b-core-option",
     environment,
     key_value,
     false,
     true,
     {},
     {},
     CheckOptionErrorCode::malformed_core_option,
     nullptr,
     &CheckOptions::b_core_options,
     "b_core_options",
     added,
     "012:RF-5.1",
     {},
     "b_core_option",
     b,
     dep_compare,
     "Core option override in KEY=VALUE form for side b."},
    {"--tolerance-hd",
     environment,
     unsigned_integer,
     false,
     false,
     "2",
     {},
     CheckOptionErrorCode::invalid_unsigned_value,
     &CheckOptions::tolerance_hd,
     nullptr,
     "tolerance_hd",
     added,
     "012:RF-5.7",
     {},
     "tolerance_hd",
     shared,
     {},
     "Maximum frame offset tolerance for HD asset events (0..600)."},
    {"--tolerance-audio",
     environment,
     unsigned_integer,
     false,
     false,
     "2",
     {},
     CheckOptionErrorCode::invalid_unsigned_value,
     &CheckOptions::tolerance_audio,
     nullptr,
     "tolerance_audio",
     added,
     "012:RF-5.7",
     {},
     "tolerance_audio",
     shared,
     {},
     "Maximum frame offset tolerance for audio events (0..600)."},
    {"--blocking-axes",
     environment,
     text,
     false,
     false,
     "inputs,hd,audio",
     {},
     no_error,
     &CheckOptions::blocking_axes,
     nullptr,
     "blocking_axes",
     added,
     "012:RF-5.7",
     {},
     "blocking_axes",
     shared,
     {},
     "Comma-separated list of blocking comparison axes (inputs,hd,audio,video,game_state)."},
}};

const std::array<FixedOptionDescriptor, 9> fixed_descriptors{{
    {"query", "--index", true, {}, {}},
    {"query", "--run-id", true, {}, {}},
    {"query", "--producer-id", true, {}, {}},
    {"query", "--sequence", true, {}, {}},
    {"query", "--language", false, "es", language_values},
    {"audit", "--run-directory", true, {}, {}},
    {"audit", "--run-id", true, {}, {}},
    {"audit", "--expected-assignments", true, {}, {}},
    {"audit", "--language", false, "es", language_values},
}};

void write_quoted(std::ostringstream &output, std::string_view value) {
    output << '"';
    for (const char character : value) {
        if (character == '"' || character == '\\')
            output << '\\';
        output << character;
    }
    output << '"';
}

void write_option(std::ostringstream &output, std::string_view command, std::string_view flag,
                  bool required, bool repeatable, std::string_view default_value,
                  std::span<const std::string_view> values, std::string_view required_group = {}) {
    output << "\n[[option]]\ncommand = ";
    write_quoted(output, command);
    output << "\nflag = ";
    write_quoted(output, flag);
    output << "\nrequired = " << (required ? "true" : "false");
    output << "\nrepeatable = " << (repeatable ? "true" : "false");
    if (!required_group.empty()) {
        output << "\nrequired_group = ";
        write_quoted(output, required_group);
    }
    if (!default_value.empty()) {
        output << "\ndefault = ";
        write_quoted(output, default_value);
    }
    if (!values.empty()) {
        output << "\nvalues = [";
        for (std::size_t index = 0; index < values.size(); ++index) {
            if (index != 0U)
                output << ", ";
            write_quoted(output, values[index]);
        }
        output << ']';
    }
    output << '\n';
}

} // namespace

std::span<const CheckOptionDescriptor> check_option_descriptors() noexcept { return descriptors; }

std::span<const FixedOptionDescriptor> fixed_option_descriptors() noexcept {
    return fixed_descriptors;
}

const CheckOptionDescriptor *find_check_option(std::string_view flag) noexcept {
    const auto found = std::find_if(descriptors.begin(), descriptors.end(),
                                    [flag](const auto &item) { return item.flag == flag; });
    return found == descriptors.end() ? nullptr : &*found;
}

const CheckOptionDescriptor *find_check_option_by_id(std::string_view id) noexcept {
    const auto found = std::find_if(descriptors.begin(), descriptors.end(),
                                    [id](const auto &item) { return item.id == id; });
    return found == descriptors.end() ? nullptr : &*found;
}

std::vector<const CheckOptionDescriptor *> check_option_group(std::string_view group) noexcept {
    std::vector<const CheckOptionDescriptor *> members;
    if (group.empty())
        return members;
    for (const auto &item : descriptors)
        if (item.required_group == group)
            members.push_back(&item);
    return members;
}

std::string_view check_option_category_code(CheckOptionCategory category) noexcept {
    switch (category) {
    case CheckOptionCategory::rom:
        return "rom";
    case CheckOptionCategory::take:
        return "take";
    case CheckOptionCategory::pack:
        return "pack";
    case CheckOptionCategory::environment:
        return "environment";
    case CheckOptionCategory::auxiliary:
        return "auxiliary";
    case CheckOptionCategory::destination:
        return "destination";
    case CheckOptionCategory::presentation:
        return "presentation";
    case CheckOptionCategory::language:
        return "language";
    }
    return "unknown";
}

std::string_view check_option_kind_code(CheckOptionKind kind) noexcept {
    switch (kind) {
    case CheckOptionKind::text:
        return "text";
    case CheckOptionKind::path:
        return "path";
    case CheckOptionKind::choice:
        return "choice";
    case CheckOptionKind::unsigned_integer:
        return "unsigned_integer";
    case CheckOptionKind::key_value:
        return "key_value";
    case CheckOptionKind::boolean_flag:
        return "boolean";
    }
    return "unknown";
}

std::string_view check_option_side_code(CheckOptionSide side) noexcept {
    switch (side) {
    case CheckOptionSide::shared:
        return "shared";
    case CheckOptionSide::a:
        return "a";
    case CheckOptionSide::b:
        return "b";
    }
    return "unknown";
}

std::string_view reference_correspondence_code(ReferenceCorrespondence correspondence) noexcept {
    switch (correspondence) {
    case ReferenceCorrespondence::same:
        return "same";
    case ReferenceCorrespondence::changed:
        return "changed";
    case ReferenceCorrespondence::added:
        return "added";
    }
    return "unknown";
}

std::string format_check_option_inventory(std::string_view ref, std::string_view commit) {
    std::ostringstream output;
    output << "# Inventario de opciones de minos publicado por `options --format toml`\n";
    output << "schema = 1\nsource = \"Ayther-Dev/AYTHER-Runtime\"\nref = ";
    write_quoted(output, ref);
    output << "\ncommit = ";
    write_quoted(output, commit);
    output << "\n\n[limits]\ncheck_arguments = " << max_check_arguments
           << "\ncheck_option_value_bytes = " << max_check_option_value_bytes
           << "\ncheck_takes = " << max_check_takes << "\nidentity_bytes = " << max_identity_bytes
           << '\n';
    for (const auto &item : descriptors)
        write_option(output, "check", item.flag, item.required, item.repeatable, item.default_value,
                     item.values, item.required_group);
    for (const auto &item : fixed_descriptors)
        write_option(output, item.command, item.flag, item.required, false, item.default_value,
                     item.values);
    return output.str();
}

namespace {

void write_json_quoted(std::ostringstream &output, std::string_view value) {
    output << '"';
    for (const unsigned char ch : value) {
        switch (ch) {
        case '"':
            output << "\\\"";
            break;
        case '\\':
            output << "\\\\";
            break;
        case '\b':
            output << "\\b";
            break;
        case '\f':
            output << "\\f";
            break;
        case '\n':
            output << "\\n";
            break;
        case '\r':
            output << "\\r";
            break;
        case '\t':
            output << "\\t";
            break;
        default:
            output << static_cast<char>(ch);
            break;
        }
    }
    output << '"';
}

} // namespace

std::string format_check_option_descriptions_json() {
    std::ostringstream output;
    output << '[';
    for (std::size_t index = 0; index < descriptors.size(); ++index) {
        if (index != 0U)
            output << ',';
        const auto &d = descriptors[index];
        output << "{\"id\":";
        write_json_quoted(output, d.id);
        output << ",\"flag\":";
        write_json_quoted(output, d.flag);
        output << ",\"kind\":";
        write_json_quoted(output, check_option_kind_code(d.kind));
        if (!d.values.empty()) {
            output << ",\"values\":[";
            for (std::size_t v = 0; v < d.values.size(); ++v) {
                if (v != 0U)
                    output << ',';
                write_json_quoted(output, d.values[v]);
            }
            output << ']';
        }
        if (!d.default_value.empty()) {
            output << ",\"default\":";
            write_json_quoted(output, d.default_value);
        }
        output << ",\"repeatable\":" << (d.repeatable ? "true" : "false")
               << ",\"required\":" << (d.required ? "true" : "false");
        if (!d.required_group.empty()) {
            output << ",\"required_group\":";
            write_json_quoted(output, d.required_group);
        }
        output << ",\"depends_on\":[";
        for (std::size_t dep = 0; dep < d.depends_on.size(); ++dep) {
            if (dep != 0U)
                output << ',';
            write_json_quoted(output, d.depends_on[dep]);
        }
        output << "],\"category\":";
        write_json_quoted(output, check_option_category_code(d.category));
        output << ",\"side\":";
        write_json_quoted(output, check_option_side_code(d.side));
        output << ",\"description_en\":";
        write_json_quoted(output, d.description_en);
        output << '}';
    }
    output << ']';
    return output.str();
}

std::string format_describe_json() {
    return "{\"contract\":\"1.0\",\"options\":" + format_check_option_descriptions_json() + "}\n";
}

std::string format_check_usage() {
    std::ostringstream output;
    output << "minos_usage: minos check";
    for (const auto &item : descriptors) {
        if (item.kind == CheckOptionKind::boolean_flag) {
            output << ' ' << (item.required ? "" : "[") << item.flag << (item.required ? "" : "]");
            continue;
        }
        output << ' ' << (item.required ? "" : "[") << item.flag << " <";
        if (item.kind == CheckOptionKind::choice) {
            for (std::size_t index = 0; index < item.values.size(); ++index)
                output << (index == 0U ? "" : "|") << item.values[index];
        } else {
            output << (item.kind == CheckOptionKind::path               ? "path"
                       : item.kind == CheckOptionKind::unsigned_integer ? "uint32"
                       : item.kind == CheckOptionKind::key_value        ? "key=value"
                                                                        : "text");
        }
        output << '>' << (item.repeatable ? "..." : "") << (item.required ? "" : "]");
    }
    output << "\nminos_usage: at least one of the material options is required: ";
    bool first = true;
    for (const auto &item : descriptors) {
        if (item.required_group != "material")
            continue;
        output << (first ? "" : ", ") << item.flag;
        first = false;
    }
    output << "\nminos_usage: minos options --format toml";
    output << "\nminos_usage: minos query|audit <options>";
    return output.str();
}

} // namespace ayther::minos
