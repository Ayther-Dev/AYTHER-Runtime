#include "request_preflight.h"

#include "capability_gate.h"
#include "capability_report.h"
#include "check_option_descriptors.h"
#include "content_hash.h"
#include "family_list.h"
#include "model_limits.h"
#include "pad_timeline.h"
#include "provider_probe.h"
#include "recording_header.h"
#include "replay_duration_limit.h"
#include "state_inspection.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <memory>
#include <random>
#include <string_view>
#include <system_error>
#include <utility>
#include <variant>

namespace ayther::minos {
namespace {

std::optional<std::wstring> environment_value(const char *name) {
#ifdef _WIN32
    char *raw{};
    std::size_t size{};
    if (_dupenv_s(&raw, &size, name) != 0 || raw == nullptr || size <= 1U) {
        std::free(raw);
        return std::nullopt;
    }
    const std::unique_ptr<char, decltype(&std::free)> value{raw, &std::free};
    return std::filesystem::path{value.get()}.wstring();
#else
    const auto *value = std::getenv(name);
    if (value == nullptr || value[0] == '\0')
        return std::nullopt;
    return std::filesystem::path{value}.wstring();
#endif
}

std::wstring wide(std::string_view text) { return std::filesystem::path{text}.wstring(); }

// The probes load the core, the ROM and the pack in a Runtime process. Its data root is
// a private temporary directory, so the probes never touch the user's Runtime data or
// the destination of the request.
class ProbeDataRoot final {
  public:
    ProbeDataRoot() {
        std::random_device random;
        std::error_code error;
        for (int attempt = 0; attempt < 8 && path_.empty(); ++attempt) {
            auto candidate = std::filesystem::temp_directory_path(error);
            if (error)
                return;
            candidate /= "ayther-qa-probe-" + std::to_string(random()) + std::to_string(random());
            if (std::filesystem::create_directory(candidate, error) && !error)
                path_ = std::move(candidate);
        }
    }
    ~ProbeDataRoot() {
        std::error_code ignored;
        if (!path_.empty())
            std::filesystem::remove_all(path_, ignored);
    }
    ProbeDataRoot(const ProbeDataRoot &) = delete;
    ProbeDataRoot &operator=(const ProbeDataRoot &) = delete;

    [[nodiscard]] std::vector<RuntimeEnvironmentEntry> environment() const {
        std::vector<RuntimeEnvironmentEntry> entries;
#ifdef _WIN32
        if (!path_.empty())
            entries.emplace_back(L"APPDATA", path_.wstring());
#else
        if (!path_.empty())
            entries.emplace_back(L"XDG_DATA_HOME", path_.wstring());
#endif
        for (const auto *key : {"SystemRoot", "WINDIR", "TEMP", "TMP"})
            if (auto value = environment_value(key))
                entries.emplace_back(wide(key), std::move(*value));
        return entries;
    }

  private:
    std::filesystem::path path_;
};

std::string sha256_hex(std::span<const std::uint8_t> bytes) {
    static constexpr char digits[] = "0123456789abcdef";
    std::string out;
    out.reserve(bytes.size() * 2U);
    for (const std::uint8_t b : bytes) {
        out.push_back(digits[b >> 4U]);
        out.push_back(digits[b & 0x0fU]);
    }
    return out;
}

void add_issue(std::vector<FieldIssue> &issues, FieldIssue issue) {
    if (std::find(issues.begin(), issues.end(), issue) == issues.end())
        issues.push_back(std::move(issue));
}

std::optional<MaterialPin> pinned(std::vector<FieldIssue> &issues, MaterialPinResult result) {
    if (const auto *issue = std::get_if<MaterialIssue>(&result)) {
        add_issue(issues, field_issue(*issue));
        return std::nullopt;
    }
    return std::get<MaterialPin>(std::move(result));
}

} // namespace

namespace {

void append_at_position(std::vector<MaterialPin> &materials, const std::vector<MaterialPin> &pins,
                        const std::size_t position) {
    for (const auto &pin : pins)
        if (pin.position == position)
            materials.push_back(pin);
}

} // namespace

std::vector<MaterialPin> material_pins(const PreflightPins &pins) {
    std::vector<MaterialPin> materials{pins.runtime, pins.rom, pins.core};
    materials.insert(materials.end(), pins.takes.begin(), pins.takes.end());
    for (const auto &timeline : pins.timelines) {
        materials.push_back(timeline);
        append_at_position(materials, pins.timeline_states, timeline.position);
        append_at_position(materials, pins.timeline_fm_sidecars, timeline.position);
    }
    if (pins.pack)
        materials.push_back(*pins.pack);
    if (pins.trust_registry)
        materials.push_back(*pins.trust_registry);
    return materials;
}

std::vector<MaterialPin> slot_material_pins(const PreflightPins &pins, std::size_t position) {
    std::vector<MaterialPin> materials{pins.runtime, pins.rom};
    if (!pins.core.path.empty())
        materials.push_back(pins.core);
    append_at_position(materials, pins.takes, position);
    append_at_position(materials, pins.timelines, position);
    append_at_position(materials, pins.timeline_states, position);
    append_at_position(materials, pins.timeline_fm_sidecars, position);
    if (pins.pack)
        materials.push_back(*pins.pack);
    if (pins.trust_registry)
        materials.push_back(*pins.trust_registry);
    return materials;
}

std::string take_field(std::size_t position) {
    std::string field{"--take["};
    field += std::to_string(position);
    field += ']';
    return field;
}

std::string timeline_field(std::size_t index) {
    std::string field{"--timeline["};
    field += std::to_string(index);
    field += ']';
    return field;
}

RequestPreflight preflight_request(const EffectiveRequest &request) {
    return validate_materials(request);
}

FormValidationResult validate_form(const std::span<const std::string_view> cli_arguments) {
    FormValidationResult result;
    const auto parsed = parse_check_options(cli_arguments);
    if (const auto *error = parsed.error()) {
        result.issues.push_back({error->option, std::string{check_option_error_code(error->code)}});
        return result;
    }
    const auto *options = parsed.options();
    if (options != nullptr && options->request_id.size() > max_identity_bytes) {
        result.issues.push_back({"--request-id", "request_id_too_long"});
    }
    if (options != nullptr && options->provider == "tessera" &&
        (options->was_given("--core") || !options->core.empty())) {
        result.issues.push_back({"--core", "provider_conflict"});
    }
    if (options != nullptr) {
        if (!options->compare) {
            if (options->was_given("--b-runtime") || !options->b_runtime.empty())
                result.issues.push_back({"--b-runtime", "compare_required"});
            if (options->was_given("--b-provider") || !options->b_provider.empty())
                result.issues.push_back({"--b-provider", "compare_required"});
            if (options->was_given("--b-core") || !options->b_core.empty())
                result.issues.push_back({"--b-core", "compare_required"});
            if (options->was_given("--b-core-option") || !options->b_core_options.empty())
                result.issues.push_back({"--b-core-option", "compare_required"});
        } else if (options->b_provider == "tessera" &&
                   (options->was_given("--b-core") || !options->b_core.empty())) {
            result.issues.push_back({"--b-core", "provider_conflict"});
        }
        auto check_tolerance = [&result](const std::string_view flag, const std::string &val) {
            if (val.empty())
                return;
            std::uint64_t parsed_val{};
            for (const char ch : val) {
                if (ch < '0' || ch > '9') {
                    result.issues.push_back({std::string{flag}, "tolerance_out_of_range"});
                    return;
                }
                parsed_val = parsed_val * 10ULL + static_cast<std::uint64_t>(ch - '0');
                if (parsed_val > 600ULL) {
                    result.issues.push_back({std::string{flag}, "tolerance_out_of_range"});
                    return;
                }
            }
        };
        check_tolerance("--tolerance-hd", options->tolerance_hd);
        check_tolerance("--tolerance-audio", options->tolerance_audio);

        if (!options->blocking_axes.empty()) {
            std::vector<std::string_view> seen_axes;
            std::string_view rem{options->blocking_axes};
            bool valid_axes = true;
            while (true) {
                const auto comma = rem.find(',');
                const auto token = comma == std::string_view::npos ? rem : rem.substr(0, comma);
                if (token != "inputs" && token != "hd" && token != "audio" && token != "video" &&
                    token != "game_state") {
                    valid_axes = false;
                    break;
                }
                if (std::find(seen_axes.begin(), seen_axes.end(), token) != seen_axes.end()) {
                    valid_axes = false;
                    break;
                }
                seen_axes.push_back(token);
                if (comma == std::string_view::npos)
                    break;
                rem.remove_prefix(comma + 1U);
            }
            if (!valid_axes)
                result.issues.push_back({"--blocking-axes", "invalid_blocking_axes"});
        }
    }
    return result;
}

FormValidationResult validate_form(const CheckOptions &options) {
    // Reconstruct the canonical CLI argument list in memory from `options` and delegate to
    // `parse_check_options` so form validation shares the exact same rules without opening files.
    std::vector<std::string> owned;
    const auto push_opt = [&owned](const std::string_view flag, const std::string &value) {
        if (!value.empty()) {
            owned.emplace_back(flag);
            owned.push_back(value);
        }
    };
    for (const auto &d : check_option_descriptors()) {
        if (d.bool_field != nullptr) {
            if (options.*(d.bool_field)) {
                owned.emplace_back(d.flag);
            }
        } else if (d.text_field != nullptr) {
            push_opt(d.flag, options.*(d.text_field));
        } else if (d.list_field != nullptr) {
            for (const auto &item : options.*(d.list_field)) {
                push_opt(d.flag, item);
            }
        }
    }
    std::vector<std::string_view> views;
    views.reserve(owned.size());
    for (const auto &s : owned) {
        views.push_back(s);
    }
    return validate_form(views);
}

RequestPreflight validate_materials(const EffectiveRequest &request) {
    RequestPreflight result;
    auto &issues = result.issues;

    // Every material: a readable regular file, pinned by content and file identity.
    auto runtime =
        pinned(issues, pin_material(MaterialPinRole::runtime, "--runtime", request.runtime));
    auto rom = pinned(issues, pin_material(MaterialPinRole::rom, "--rom", request.rom));
    std::optional<MaterialPin> core;
    if (request.provider != "tessera") {
        core = pinned(issues, pin_material(MaterialPinRole::core, "--core", request.core));
    }
    std::optional<MaterialPin> trust_registry;
    bool trust_registry_valid = true;
    if (!request.trust_registry.empty()) {
        trust_registry = pinned(issues, pin_material(MaterialPinRole::trust_registry,
                                                     "--trust-registry", request.trust_registry));
        trust_registry_valid = trust_registry.has_value();
    }
    // `--pack-mode original` keeps the pack unloaded (RNF-6): it is neither pinned nor probed.
    const bool pack_used = request.pack.has_value() && request.pack_mode == "hd";
    std::optional<MaterialPin> pack;
    if (pack_used)
        pack = pinned(issues, pin_material(MaterialPinRole::pack, "--pack", *request.pack));

    // Each take is validated from the bytes it was pinned with.
    struct TakeStateFacts {
        std::string field;
        std::optional<RecordingProvenance> provenance;
        std::optional<StateInspectionResult> state;
    };
    std::vector<MaterialPin> takes;
    std::vector<TakeFacts> take_facts;
    std::vector<TakeStateFacts> take_state_facts;
    for (std::size_t position = 0; position < request.takes.size(); ++position) {
        auto content = pin_material_content(MaterialPinRole::take, take_field(position),
                                            request.takes[position], position, max_recording_bytes);
        if (const auto *issue = std::get_if<MaterialIssue>(&content)) {
            add_issue(issues, field_issue(*issue));
            continue;
        }
        auto &pinned_take = std::get<PinnedContent>(content);
        auto inspection = inspect_take(pinned_take.bytes);
        if (const auto *code = std::get_if<std::string>(&inspection)) {
            add_issue(issues, {take_field(position), *code});
            continue;
        }
        // D-2 (RF-2.2): a damaged initial state is found here, before admission, not when the
        // Runtime restores it.
        if (auto state = take_state_issue(pinned_take.bytes)) {
            add_issue(issues, {take_field(position), std::move(*state)});
            continue;
        }
        // .arp v9: a damaged FM register shadow is found here too, not when the Runtime seeds.
        if (auto registers = take_fm_registers_issue(pinned_take.bytes)) {
            add_issue(issues, {take_field(position), std::move(*registers)});
            continue;
        }
        TakeStateFacts ts;
        ts.field = take_field(position);
        ts.provenance = extract_take_provenance(pinned_take.bytes);
        if (const auto raw_state = extract_take_initial_state(pinned_take.bytes)) {
            ts.state = inspect_state_bytes(std::as_bytes(std::span{*raw_state}));
        }
        take_state_facts.push_back(std::move(ts));
        takes.push_back(std::move(pinned_take.pin));
        take_facts.push_back(std::get<TakeFacts>(std::move(inspection)));
    }

    // Spec 006 (RF-2, RF-3): each pad timeline is parsed and bounded from its pinned bytes;
    // the bookmark it starts from and the `.fm` next to it are pinned with its position.
    std::vector<MaterialPin> timelines;
    std::vector<TimelineFacts> timeline_facts;
    std::vector<MaterialPin> timeline_states;
    std::vector<MaterialPin> timeline_fm_sidecars;
    for (std::size_t index = 0; index < request.timelines.size(); ++index) {
        const auto position = request.takes.size() + index;
        const auto field = timeline_field(index);
        auto content = pin_material_content(MaterialPinRole::timeline, field,
                                            request.timelines[index], position, max_timeline_bytes);
        if (const auto *issue = std::get_if<MaterialIssue>(&content)) {
            add_issue(issues, field_issue(*issue));
            continue;
        }
        auto &pinned_timeline = std::get<PinnedContent>(content);
        auto inspection = inspect_timeline(pinned_timeline.bytes,
                                           std::filesystem::path{request.timelines[index]});
        if (const auto *rejected = std::get_if<TimelineInspectionIssue>(&inspection)) {
            add_issue(issues, {field, rejected->code});
            std::string diagnostic{"minos_diagnostic: "};
            diagnostic += rejected->code;
            diagnostic += " field=";
            diagnostic += field;
            if (rejected->line != 0U) {
                diagnostic += " line=";
                diagnostic += std::to_string(rejected->line);
            }
            diagnostic += " reason=";
            diagnostic += rejected->reason;
            result.diagnostics.push_back(std::move(diagnostic));
            continue;
        }
        auto &facts = std::get<TimelineFacts>(inspection);
        if (facts.start == TimelineStartKind::state &&
            facts.timeline.format_version == TimelineFormatVersion::v1_0) {
            auto state =
                pin_material(MaterialPinRole::timeline_state, field, facts.state_path, position);
            if (std::holds_alternative<MaterialIssue>(state)) {
                add_issue(issues, {field, "timeline_state_unavailable"});
                continue;
            }
            timeline_states.push_back(std::get<MaterialPin>(std::move(state)));
            if (!facts.fm_sidecar.empty()) {
                auto sidecar =
                    pin_material_content(MaterialPinRole::timeline_fm_sidecar, field,
                                         facts.fm_sidecar, position, timeline_fm_sidecar_bytes);
                const auto *pinned_sidecar = std::get_if<PinnedContent>(&sidecar);
                if (pinned_sidecar == nullptr ||
                    pinned_sidecar->bytes.size() != timeline_fm_sidecar_bytes) {
                    add_issue(issues, {field, "timeline_fm_sidecar_invalid"});
                    continue;
                }
                timeline_fm_sidecars.push_back(pinned_sidecar->pin);
            }
        }
        timelines.push_back(std::move(pinned_timeline.pin));
        timeline_facts.push_back(std::move(facts));
    }

    // The Runtime probes the core with the ROM and the pack (contracts.md C5).
    std::optional<RuntimeBinaryIdentity> identity;
    if (runtime) {
        const auto identified = identify_runtime_binary(request.runtime);
        if (const auto *binary = std::get_if<RuntimeBinaryIdentity>(&identified))
            identity = *binary;
        else
            add_issue(issues, {"--runtime", "runtime_identity_unavailable"});
    }
    const ProbeDataRoot data_root;
    // C1: the Runtime offers the capabilities and protocol the presentation needs.
    std::optional<ContractVersion> protocol;
    std::string runtime_version;
    if (identity) {
        const auto queried = query_runtime_process(*identity, {L"--qa-capabilities"},
                                                   data_root.environment(), 64U * 1024U, 15'000U);
        const auto *output = std::get_if<RuntimeQueryOutput>(&queried);
        const auto decoded = output != nullptr && output->exit_code == 0
                                 ? decode_runtime_capability_report(output->output)
                                 : CapabilityReportResult{CapabilityReportError::malformed_report};
        const auto *offer = std::get_if<CapabilitySet>(&decoded);
        CapabilityGate gate;
        const bool negotiated = offer != nullptr && gate.negotiate(*offer);
        if (offer != nullptr && !negotiated &&
            gate.check().error == CapabilityError::incompatible_version &&
            gate.check().contract == ContractKind::runtime) {
            add_issue(issues, {"--runtime", "runtime_protocol_incompatible"});
            std::string found_versions;
            const auto &offered = offer->contracts[static_cast<std::size_t>(ContractKind::runtime)];
            for (std::size_t i = 0; i < offered.size(); ++i) {
                if (i != 0U)
                    found_versions.push_back(',');
                found_versions +=
                    std::to_string(offered[i].major) + '.' + std::to_string(offered[i].minor);
            }
            if (found_versions.empty())
                found_versions = "none";
            result.diagnostics.push_back(
                "minos_diagnostic: runtime_protocol_incompatible expected=2.0 found=" +
                found_versions);
        } else if (!negotiated) {
            add_issue(issues, {"--runtime", "runtime_incompatible"});
        } else {
            std::uint32_t newest_take = 0;
            for (const TakeFacts &facts : take_facts)
                newest_take = std::max(newest_take, facts.version);
            auto chosen = negotiate_runtime_protocol(
                *offer, ProtocolNeeds{request.presentation, !request.timelines.empty(),
                                      request.at_end == "close", newest_take, request.provider});
            if (auto *issue = std::get_if<FieldIssue>(&chosen))
                add_issue(issues, std::move(*issue));
            else
                protocol = std::get<ContractVersion>(chosen);
        }
    }
    std::optional<CoreProbe> core_probe;
    std::optional<ProviderProbe> a_provider_probe;
    std::optional<ExecutionIdentity> pins_execution_identity;
    std::optional<std::string> tessera_content_digest;
    if (identity && request.provider == "tessera" && rom && issues.empty()) {
        const auto probed = run_provider_probe_subprocess(
            request.runtime, "tessera", request.rom, {}, pack_used ? *request.pack : "",
            pack_used ? std::filesystem::path{request.trust_registry} : std::filesystem::path{});
        if (probed) {
            for (auto &issue : validate_provider_probe(*probed, pack_used)) {
                add_issue(issues, std::move(issue));
            }
            if (probed->ok && probed->timing_fps > 0.0) {
                CoreProbe synthesized;
                synthesized.timing_fps = probed->timing_fps;
                core_probe = std::move(synthesized);
                pins_execution_identity = build_execution_identity(
                    *probed, runtime ? sha256_hex(runtime->content.sha256) : std::string{},
                    runtime_version);
                if (!request.conditions.core_options.empty()) {
                    pins_execution_identity->core.config_digest = compute_core_config_digest(
                        request.conditions.core_options, request.conditions.patch,
                        request.conditions.subsystems, request.conditions.mute_buses,
                        request.conditions.video_output, request.conditions.shaders,
                        request.conditions.profile);
                }
                tessera_content_digest = probed->tessera_content_digest;
            }
            a_provider_probe = *probed;
        }
    }
    if (identity && core && rom) {
        const CoreProbeLaunch launch{request.rom, request.conditions.core_options,
                                     request.conditions.patch};
        auto probed = probe_core(*identity, request.core, launch, data_root.environment());
        if (auto *issue = std::get_if<FieldIssue>(&probed)) {
            add_issue(issues, std::move(*issue));
        } else {
            core_probe = std::get<CoreProbe>(std::move(probed));
            if (auto code = core_issue(*core_probe, request.rom)) {
                add_issue(issues, {"--core", std::move(*code)});
            } else {
                ExecutionIdentity eid;
                eid.core.provider = "libretro";
                eid.core.family =
                    std::string(resolve_core_family("libretro", core_probe->library_name));
                eid.core.declared_version = core_probe->library_version;
                eid.core.binary_digest = sha256_hex(core->content.sha256);
                eid.core.config_digest = compute_core_config_digest(
                    request.conditions.core_options, request.conditions.patch,
                    request.conditions.subsystems, request.conditions.mute_buses,
                    request.conditions.video_output, request.conditions.shaders,
                    request.conditions.profile);
                if (runtime) {
                    eid.runtime_digest = sha256_hex(runtime->content.sha256);
                }
                eid.runtime_version = runtime_version;
                pins_execution_identity = std::move(eid);
            }
        }
    }

    std::optional<MaterialPin> b_runtime;
    std::optional<MaterialPin> b_core;
    std::optional<RuntimeBinaryIdentity> b_runtime_identity;
    std::optional<CoreProbe> b_core_probe;
    std::optional<ProviderProbe> b_provider_probe;
    std::optional<ExecutionIdentity> b_execution_identity;
    std::optional<std::string> b_tessera_content_digest;
    if (request.compare && rom) {
        const bool same_rt_path = request.b_runtime.empty() || request.b_runtime == request.runtime;
        const std::string &b_runtime_version = runtime_version;
        if (same_rt_path && runtime && identity) {
            b_runtime = *runtime;
            b_runtime_identity = *identity;
        } else {
            auto b_rt_pin =
                pin_material(MaterialPinRole::runtime, "--b-runtime", request.b_runtime, 0);
            if (const auto *issue = std::get_if<MaterialIssue>(&b_rt_pin)) {
                add_issue(issues, field_issue(*issue));
            } else {
                b_runtime = std::get<MaterialPin>(std::move(b_rt_pin));
                auto b_id = identify_runtime_binary(b_runtime->path);
                if (const auto *binary = std::get_if<RuntimeBinaryIdentity>(&b_id)) {
                    b_runtime_identity = *binary;
                } else {
                    add_issue(issues, {"--b-runtime", "runtime_identity_unavailable"});
                }
            }
        }

        if (b_runtime_identity && request.b_provider == "tessera") {
            const auto b_rt_path = request.b_runtime.empty() ? request.runtime : request.b_runtime;
            const auto probed = run_provider_probe_subprocess(
                b_rt_path, "tessera", request.rom, {}, pack_used ? *request.pack : "",
                pack_used ? std::filesystem::path{request.trust_registry}
                          : std::filesystem::path{});
            if (probed) {
                for (auto &issue : validate_provider_probe(*probed, pack_used)) {
                    add_issue(issues, {"--b-provider", std::move(issue.code)});
                }
                if (probed->ok && probed->timing_fps > 0.0) {
                    CoreProbe synthesized;
                    synthesized.timing_fps = probed->timing_fps;
                    b_core_probe = std::move(synthesized);
                    b_execution_identity = build_execution_identity(
                        *probed, b_runtime ? sha256_hex(b_runtime->content.sha256) : std::string{},
                        b_runtime_version);
                    if (!request.b_core_options.empty()) {
                        b_execution_identity->core.config_digest = compute_core_config_digest(
                            request.b_core_options, request.conditions.patch,
                            request.conditions.subsystems, request.conditions.mute_buses,
                            request.conditions.video_output, request.conditions.shaders,
                            request.conditions.profile);
                    }
                    b_tessera_content_digest = probed->tessera_content_digest;
                }
                b_provider_probe = *probed;
            }
        } else if (b_runtime_identity && request.b_provider == "libretro") {
            auto b_core_pin = pin_material(MaterialPinRole::core, "--b-core", request.b_core, 0);
            if (const auto *issue = std::get_if<MaterialIssue>(&b_core_pin)) {
                add_issue(issues, field_issue(*issue));
            } else {
                b_core = std::get<MaterialPin>(std::move(b_core_pin));
                const CoreProbeLaunch b_launch{request.rom, request.b_core_options,
                                               request.conditions.patch};
                auto probed = probe_core(*b_runtime_identity, request.b_core, b_launch,
                                         data_root.environment());
                if (auto *probe_err = std::get_if<FieldIssue>(&probed)) {
                    add_issue(issues, {"--b-core", std::move(probe_err->code)});
                } else {
                    b_core_probe = std::get<CoreProbe>(std::move(probed));
                    if (auto code = core_issue(*b_core_probe, request.rom)) {
                        add_issue(issues, {"--b-core", std::move(*code)});
                    } else {
                        ExecutionIdentity eid_b;
                        eid_b.core.provider = "libretro";
                        eid_b.core.family = std::string(
                            resolve_core_family("libretro", b_core_probe->library_name));
                        eid_b.core.declared_version = b_core_probe->library_version;
                        eid_b.core.binary_digest = sha256_hex(b_core->content.sha256);
                        eid_b.core.config_digest = compute_core_config_digest(
                            request.b_core_options, request.conditions.patch,
                            request.conditions.subsystems, request.conditions.mute_buses,
                            request.conditions.video_output, request.conditions.shaders,
                            request.conditions.profile);
                        if (b_runtime) {
                            eid_b.runtime_digest = sha256_hex(b_runtime->content.sha256);
                        }
                        eid_b.runtime_version = b_runtime_version;
                        b_execution_identity = std::move(eid_b);
                    }
                }
            }
        }

        if (pins_execution_identity && b_execution_identity &&
            *pins_execution_identity == *b_execution_identity) {
            add_issue(issues, {"--compare", "compare_identical_sides"});
        }
    }
    // Spec 012 (RF-4.5..4.7, A-3): resolve `timeline 2.0` state entries only after probing the
    // core, and pin/read only the chosen state file.
    if (pins_execution_identity) {
        for (std::size_t index = 0; index < timeline_facts.size(); ++index) {
            auto &facts = timeline_facts[index];
            if (facts.timeline.format_version != TimelineFormatVersion::v2_0 ||
                facts.start != TimelineStartKind::state) {
                continue;
            }
            const auto position = request.takes.size() + index;
            const auto field = timeline_field(index);
            const auto resolved = resolve_timeline_state_for_core(
                facts.timeline, facts.timeline_file, pins_execution_identity->core.family,
                pins_execution_identity->core.declared_version);
            if (!resolved.ok) {
                add_issue(issues, {field, "timeline_state_missing_for_core"});
                result.diagnostics.push_back(
                    "minos_diagnostic: timeline_state_missing_for_core field=" + field + " " +
                    resolved.diagnostic);
                continue;
            }
            facts.state_path = resolved.state_path;
            facts.state_selector = resolved.selector_text;
            auto state =
                pin_material(MaterialPinRole::timeline_state, field, facts.state_path, position);
            if (std::holds_alternative<MaterialIssue>(state)) {
                add_issue(issues, {field, "timeline_state_unavailable"});
                continue;
            }
            timeline_states.push_back(std::get<MaterialPin>(std::move(state)));
            const auto sidecar_path = timeline_fm_sidecar_path(facts.state_path);
            std::error_code ignored;
            if (std::filesystem::is_regular_file(sidecar_path, ignored)) {
                facts.fm_sidecar = sidecar_path;
                auto sidecar =
                    pin_material_content(MaterialPinRole::timeline_fm_sidecar, field,
                                         facts.fm_sidecar, position, timeline_fm_sidecar_bytes);
                const auto *pinned_sidecar = std::get_if<PinnedContent>(&sidecar);
                if (pinned_sidecar == nullptr ||
                    pinned_sidecar->bytes.size() != timeline_fm_sidecar_bytes) {
                    add_issue(issues, {field, "timeline_fm_sidecar_invalid"});
                    continue;
                }
                timeline_fm_sidecars.push_back(pinned_sidecar->pin);
            }
        }
        // Spec 012 (RF-4.9, RF-4.10, A-4): inspect and validate every pinned timeline initial
        // state (both v1.0 and v2.0) against the probed provider/core before admission.
        for (std::size_t index = 0; index < timeline_facts.size(); ++index) {
            const auto &facts = timeline_facts[index];
            if (facts.start != TimelineStartKind::state || facts.state_path.empty()) {
                continue;
            }
            std::error_code exists_ec;
            if (!std::filesystem::is_regular_file(facts.state_path, exists_ec)) {
                continue;
            }
            const auto field = timeline_field(index);
            const auto state_insp = inspect_state_file(facts.state_path);
            const auto compat = check_state_against_probe(
                state_insp, pins_execution_identity->core.provider,
                pins_execution_identity->core.family, pins_execution_identity->core.binary_digest,
                pins_execution_identity->core.config_digest, tessera_content_digest);
            if (compat.error != StateCompatibilityError::none) {
                const auto code = std::string{timeline_state_issue_code(compat.error)};
                add_issue(issues, {field, code});
                std::string diag = "minos_diagnostic: ";
                diag += code;
                diag += " field=";
                diag += field;
                diag += " state_family=";
                diag += compat.state_family;
                diag += " target_family=";
                diag += compat.target_family;
                diag += ' ';
                diag += compat.detail;
                result.diagnostics.push_back(std::move(diag));
            }
        }
        // Spec 012 (RF-3.7, T-TAKE-2): verify v11 provenance and initial state checkpoint per take
        // before admission.
        for (const auto &ts : take_state_facts) {
            if (ts.provenance.has_value() &&
                ts.provenance->emulator_id != pins_execution_identity->core.family) {
                add_issue(issues, {ts.field, "take_state_core_mismatch"});
                result.diagnostics.push_back(
                    "minos_diagnostic: take_state_core_mismatch field=" + ts.field +
                    " provenance_family=" + ts.provenance->emulator_id +
                    " target_family=" + pins_execution_identity->core.family);
                continue;
            }
            if (ts.state.has_value()) {
                const auto compat = check_state_against_probe(
                    *ts.state, pins_execution_identity->core.provider,
                    pins_execution_identity->core.family,
                    pins_execution_identity->core.binary_digest,
                    pins_execution_identity->core.config_digest, tessera_content_digest);
                if (compat.error != StateCompatibilityError::none) {
                    const auto code = std::string{take_state_issue_code(compat.error)};
                    add_issue(issues, {ts.field, code});
                    result.diagnostics.push_back(
                        "minos_diagnostic: " + code + " field=" + ts.field +
                        " state_family=" + compat.state_family +
                        " target_family=" + compat.target_family + " " + compat.detail);
                }
            }
        }
    }

    // Spec 012 (RF-5.3, A-5): validate side b materials & .fm symmetry in compare mode.
    std::vector<MaterialPin> b_timeline_states;
    std::vector<MaterialPin> b_timeline_fm_sidecars;
    if (request.compare && b_execution_identity) {
        for (std::size_t index = 0; index < timeline_facts.size(); ++index) {
            const auto &facts = timeline_facts[index];
            if (facts.start != TimelineStartKind::state) {
                continue;
            }
            const auto position = request.takes.size() + index;
            const auto field = timeline_field(index);
            std::filesystem::path b_state_path = facts.state_path;
            if (facts.timeline.format_version == TimelineFormatVersion::v2_0) {
                const auto resolved_b = resolve_timeline_state_for_core(
                    facts.timeline, facts.timeline_file, b_execution_identity->core.family,
                    b_execution_identity->core.declared_version);
                if (!resolved_b.ok) {
                    add_issue(issues, {field, "timeline_state_missing_for_core"});
                    result.diagnostics.push_back(
                        "minos_diagnostic: timeline_state_missing_for_core field=" + field +
                        " position=" + std::to_string(position) + " side=b " +
                        resolved_b.diagnostic);
                    continue;
                }
                b_state_path = resolved_b.state_path;
                auto b_pin =
                    pin_material(MaterialPinRole::timeline_state, field, b_state_path, position);
                if (std::holds_alternative<MaterialIssue>(b_pin)) {
                    add_issue(issues, {field, "timeline_state_unavailable"});
                    result.diagnostics.push_back(
                        "minos_diagnostic: timeline_state_unavailable field=" + field +
                        " position=" + std::to_string(position) + " side=b");
                    continue;
                }
                b_timeline_states.push_back(std::get<MaterialPin>(std::move(b_pin)));
            }
            std::error_code exists_ec;
            if (!b_state_path.empty() &&
                std::filesystem::is_regular_file(b_state_path, exists_ec)) {
                const auto b_state_insp = inspect_state_file(b_state_path);
                const auto b_compat = check_state_against_probe(
                    b_state_insp, b_execution_identity->core.provider,
                    b_execution_identity->core.family, b_execution_identity->core.binary_digest,
                    b_execution_identity->core.config_digest, b_tessera_content_digest);
                if (b_compat.error != StateCompatibilityError::none) {
                    const auto code = std::string{timeline_state_issue_code(b_compat.error)};
                    add_issue(issues, {field, code});
                    std::string diag = "minos_diagnostic: ";
                    diag += code;
                    diag += " field=";
                    diag += field;
                    diag += " position=";
                    diag += std::to_string(position);
                    diag += " side=b state_family=";
                    diag += b_compat.state_family;
                    diag += " target_family=";
                    diag += b_compat.target_family;
                    diag += ' ';
                    diag += b_compat.detail;
                    result.diagnostics.push_back(std::move(diag));
                }
                const auto b_sidecar_path = timeline_fm_sidecar_path(b_state_path);
                std::error_code ignored;
                const bool has_fm_a = !facts.fm_sidecar.empty();
                const bool has_fm_b = std::filesystem::is_regular_file(b_sidecar_path, ignored);
                if (has_fm_a != has_fm_b) {
                    add_issue(issues, {field, "compare_fm_sidecar_asymmetric"});
                    result.diagnostics.push_back(
                        "minos_diagnostic: compare_fm_sidecar_asymmetric field=" + field +
                        " position=" + std::to_string(position));
                } else if (has_fm_b) {
                    auto b_sidecar =
                        pin_material_content(MaterialPinRole::timeline_fm_sidecar, field,
                                             b_sidecar_path, position, timeline_fm_sidecar_bytes);
                    const auto *pinned_b_sidecar = std::get_if<PinnedContent>(&b_sidecar);
                    if (pinned_b_sidecar == nullptr ||
                        pinned_b_sidecar->bytes.size() != timeline_fm_sidecar_bytes) {
                        add_issue(issues, {field, "timeline_fm_sidecar_invalid"});
                        result.diagnostics.push_back(
                            "minos_diagnostic: timeline_fm_sidecar_invalid field=" + field +
                            " position=" + std::to_string(position) + " side=b");
                    } else {
                        b_timeline_fm_sidecars.push_back(pinned_b_sidecar->pin);
                    }
                }
            }
        }
        for (const auto &ts : take_state_facts) {
            if (ts.provenance.has_value() &&
                ts.provenance->emulator_id != b_execution_identity->core.family) {
                add_issue(issues, {ts.field, "take_state_core_mismatch"});
                result.diagnostics.push_back(
                    "minos_diagnostic: take_state_core_mismatch field=" + ts.field +
                    " side=b provenance_family=" + ts.provenance->emulator_id +
                    " target_family=" + b_execution_identity->core.family);
                continue;
            }
            if (ts.state.has_value()) {
                const auto b_compat = check_state_against_probe(
                    *ts.state, b_execution_identity->core.provider,
                    b_execution_identity->core.family, b_execution_identity->core.binary_digest,
                    b_execution_identity->core.config_digest, b_tessera_content_digest);
                if (b_compat.error != StateCompatibilityError::none) {
                    const auto code = std::string{take_state_issue_code(b_compat.error)};
                    add_issue(issues, {ts.field, code});
                    result.diagnostics.push_back(
                        "minos_diagnostic: " + code + " field=" + ts.field +
                        " side=b state_family=" + b_compat.state_family +
                        " target_family=" + b_compat.target_family + " " + b_compat.detail);
                }
            }
        }
    }

    std::optional<PackProbe> pack_probe;
    if (identity && pack && trust_registry_valid) {
        const std::optional<std::filesystem::path> registry =
            request.trust_registry.empty()
                ? std::nullopt
                : std::optional<std::filesystem::path>{request.trust_registry};
        auto probed = probe_pack(*identity, *request.pack, registry, data_root.environment());
        if (auto *probe_issue = std::get_if<FieldIssue>(&probed)) {
            add_issue(issues, std::move(*probe_issue));
        } else {
            pack_probe = std::get<PackProbe>(std::move(probed));
            if (auto unusable = pack_issue(*pack_probe))
                add_issue(issues, std::move(*unusable));
            else if (auto profile = profile_issue(request.conditions.profile, *pack_probe))
                add_issue(issues, std::move(*profile));
        }
    }

    // The takes and the pack must belong to the ROM, and each take must fit in 900 s at
    // the timing the core reports for that ROM.
    const bool usable_pack = pack_probe && pack_probe->reason.empty();
    if (rom) {
        if (usable_pack)
            if (auto code = pack_game_issue(pack_probe->game_id, rom->crc32))
                add_issue(issues, {"--pack", std::move(*code)});
        for (std::size_t index = 0; index < take_facts.size(); ++index) {
            const auto pack_game =
                usable_pack ? std::optional<std::string_view>{pack_probe->game_id} : std::nullopt;
            if (auto code = take_game_issue(take_facts[index].game_id, rom->crc32, pack_game))
                add_issue(issues, {take_field(takes[index].position), std::move(*code)});
        }
    }
    std::vector<CompiledTimelinePin> compiled_timelines;
    if (core_probe && !core_issue(*core_probe, request.rom)) {
        for (std::size_t index = 0; index < take_facts.size(); ++index) {
            if (auto issue =
                    take_duration_issue(take_facts[index].frame_count, core_probe->timing_fps)) {
                if (issue->field == "--take")
                    issue->field = take_field(takes[index].position);
                add_issue(issues, std::move(*issue));
            }
        }
        // Spec 006 (RF-2.4) & Spec 012 (RF-5.2, A-7): compile each timeline once at side a's fps.
        for (std::size_t index = 0; index < timeline_facts.size(); ++index) {
            if (auto issue = timeline_duration_issue(timeline_facts[index].timeline,
                                                     core_probe->timing_fps)) {
                if (issue->field == "--timeline")
                    issue->field = timelines[index].field;
                add_issue(issues, std::move(*issue));
            } else if (core_probe->timing_fps && *core_probe->timing_fps > 0.0) {
                const auto compiled =
                    compile_pad_timeline(timeline_facts[index].timeline, *core_probe->timing_fps);
                if (compiled.error == TimelineCompileError::none) {
                    auto encoded = encode_compiled_timeline(compiled.compiled);
                    const auto sha = sha256_hex(identify_content(encoded).sha256);
                    compiled_timelines.push_back(
                        {compiled.compiled, std::move(encoded), std::move(sha)});
                }
            }
        }
    }

    // Spec 012 (RF-5.2, RF-5.7, A-5): compare timing & blocking axes preflight.
    if (request.compare) {
        auto resolve_region = [](const std::optional<ProviderProbe> &pp,
                                 const std::optional<CoreProbe> &cp) -> std::string {
            if (pp && !pp->video_region.empty() && pp->video_region != "unknown")
                return pp->video_region;
            if (cp && cp->timing_fps && *cp->timing_fps > 0.0)
                return *cp->timing_fps <= 52.0 ? "pal" : "ntsc";
            return "unknown";
        };
        const std::string region_a = resolve_region(a_provider_probe, core_probe);
        const std::string region_b = resolve_region(b_provider_probe, b_core_probe);
        if (!core_probe || !core_probe->timing_fps || *core_probe->timing_fps <= 0.0 ||
            region_a == "unknown") {
            add_issue(issues, {"--provider", "provider_timing_unavailable"});
            result.diagnostics.push_back("minos_diagnostic: provider_timing_unavailable side=a");
        }
        if (!b_core_probe || !b_core_probe->timing_fps || *b_core_probe->timing_fps <= 0.0 ||
            region_b == "unknown") {
            add_issue(issues, {"--b-provider", "provider_timing_unavailable"});
            result.diagnostics.push_back("minos_diagnostic: provider_timing_unavailable side=b");
        }
        if (region_a != "unknown" && region_b != "unknown" && region_a != region_b) {
            add_issue(issues, {"--compare", "compare_timing_mismatch"});
            result.diagnostics.push_back("minos_diagnostic: compare_timing_mismatch region_a=" +
                                         region_a + " region_b=" + region_b);
        }
        if (b_core_probe && b_core_probe->timing_fps && *b_core_probe->timing_fps > 0.0) {
            for (std::size_t index = 0; index < take_facts.size(); ++index) {
                if (auto issue = take_duration_issue(take_facts[index].frame_count,
                                                     b_core_probe->timing_fps)) {
                    const auto f =
                        issue->field == "--take" ? take_field(takes[index].position) : issue->field;
                    add_issue(issues, {f, issue->code});
                    result.diagnostics.push_back("minos_diagnostic: " + issue->code +
                                                 " side=b field=" + f);
                }
            }
            for (std::size_t index = 0;
                 index < compiled_timelines.size() && index < timelines.size(); ++index) {
                const auto dur = validate_replay_duration(compiled_timelines[index].compiled.frames,
                                                          *b_core_probe->timing_fps);
                if (dur.error != ReplayDurationError::none) {
                    const std::string code = dur.error == ReplayDurationError::duration_too_long
                                                 ? "timeline_too_long"
                                                 : "timeline_empty";
                    add_issue(issues, {timelines[index].field, code});
                    result.diagnostics.push_back("minos_diagnostic: " + code +
                                                 " side=b field=" + timelines[index].field);
                }
            }
        }
        if (pins_execution_identity && b_execution_identity) {
            auto det_axes_for = [](const std::optional<ProviderProbe> &pp,
                                   const ExecutionIdentity &eid) -> std::vector<std::string> {
                if (pp && !pp->deterministic_axes.empty())
                    return pp->deterministic_axes;
                if (eid.core.provider == "tessera" || eid.core.family == "gpgx")
                    return {"inputs", "hd", "audio", "video", "game_state"};
                return {"inputs", "hd", "audio"};
            };
            const auto axes_a = det_axes_for(a_provider_probe, *pins_execution_identity);
            const auto axes_b = det_axes_for(b_provider_probe, *b_execution_identity);
            for (const auto axis : request.tolerances.blocking) {
                const auto name = compare_axis_code(axis);
                const bool in_a = std::find(axes_a.begin(), axes_a.end(), name) != axes_a.end();
                const bool in_b = std::find(axes_b.begin(), axes_b.end(), name) != axes_b.end();
                if (!in_a || !in_b) {
                    add_issue(issues, {"--blocking-axes", "compare_axis_not_blockable"});
                    result.diagnostics.push_back(
                        "minos_diagnostic: compare_axis_not_blockable axis=" + std::string{name} +
                        " side=" + (!in_a ? "a" : "b"));
                }
            }
        }
    }

    if (!issues.empty())
        return result;
    PreflightPins pins{std::move(*runtime),
                       std::move(*rom),
                       core ? std::move(*core) : MaterialPin{},
                       std::move(takes),
                       std::move(take_facts),
                       std::move(pack),
                       std::move(trust_registry),
                       std::move(*identity),
                       core_probe ? std::move(*core_probe) : CoreProbe{},
                       std::move(pack_probe),
                       *protocol};
    pins.timelines = std::move(timelines);
    pins.timeline_facts = std::move(timeline_facts);
    pins.timeline_states = std::move(timeline_states);
    pins.timeline_fm_sidecars = std::move(timeline_fm_sidecars);
    pins.execution_identity = std::move(pins_execution_identity);
    pins.a_provider_probe = std::move(a_provider_probe);
    pins.b_runtime = std::move(b_runtime);
    pins.b_core = std::move(b_core);
    pins.b_runtime_identity = std::move(b_runtime_identity);
    pins.b_core_probe = std::move(b_core_probe);
    pins.b_provider_probe = std::move(b_provider_probe);
    pins.b_execution_identity = std::move(b_execution_identity);
    pins.b_timeline_states = std::move(b_timeline_states);
    pins.b_timeline_fm_sidecars = std::move(b_timeline_fm_sidecars);
    pins.compiled_timelines = std::move(compiled_timelines);
    result.pins = std::move(pins);
    return result;
}

} // namespace ayther::minos
