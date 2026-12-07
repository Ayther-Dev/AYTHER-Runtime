#pragma once

#include "runtime_options.h"

#include <optional>
#include <string>
#include <vector>

namespace ayther::runtime {

// Spec 012 (§2.3, §4.2.3, RF-3.4, RF-3.5, RF-3.6, RF-5.7): structured probe output for
// `ayther_runtime --qa-probe-provider`.
struct ProviderProbeReport {
    bool ok{};
    std::string error_code;
    std::string provider;
    std::string family;
    std::string declared_version;
    std::string binary_digest;
    std::string config_digest;
    std::optional<std::string> backend_id;
    std::optional<std::string> tessera_content_digest;
    std::vector<std::string> systems_supported;
    std::string rom_system;
    std::string video_region{"unknown"};
    double timing_fps{};
    bool pack_supported{true};
    std::optional<std::string> pack_reason;
    std::vector<std::string> deterministic_axes;
    std::vector<std::string> available_axes;
};

[[nodiscard]] ProviderProbeReport probe_provider(const RuntimeOptions &options);
[[nodiscard]] std::string format_provider_probe_json(const ProviderProbeReport &report);
[[nodiscard]] int run_qa_provider_probe(const RuntimeOptions &options) noexcept;

} // namespace ayther::runtime
