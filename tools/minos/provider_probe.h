#pragma once

#include "execution_identity.h"
#include "field_issue.h"

#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace ayther::minos {

struct ProviderProbe {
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

[[nodiscard]] std::optional<ProviderProbe>
parse_provider_probe_output(std::string_view stdout_text);

[[nodiscard]] std::optional<ProviderProbe>
run_provider_probe_subprocess(const std::filesystem::path &runtime_exe, std::string_view provider,
                              const std::filesystem::path &rom_path,
                              const std::filesystem::path &core_path = {},
                              const std::filesystem::path &pack_path = {},
                              const std::filesystem::path &trust_registry_path = {});

// Spec 012 (T-PROTO-5, T-PROTO-6, T-PROTO-7): validates a ProviderProbe against request
// requirements before creating the output directory.
[[nodiscard]] std::vector<FieldIssue> validate_provider_probe(const ProviderProbe &probe,
                                                              bool has_pack);

// Spec 012 (A-1): derives ExecutionIdentity from a ProviderProbe and Runtime identity.
[[nodiscard]] ExecutionIdentity build_execution_identity(const ProviderProbe &probe,
                                                         std::string_view runtime_digest,
                                                         std::string_view runtime_version);

} // namespace ayther::minos
