#pragma once

#include <optional>
#include <string>

namespace ayther::minos {

// Spec 012 (RF-3.2, RF-3.9, RF-5.1; plan §2.2, A-1): core and execution identities.
struct CoreIdentity {
    std::string provider{"libretro"};
    std::string family;
    std::string declared_version;
    std::string binary_digest;
    std::string config_digest;
    std::optional<std::string> backend_id;

    bool operator==(const CoreIdentity &) const = default;
};

struct ExecutionIdentity {
    CoreIdentity core;
    std::string runtime_digest;
    std::string runtime_version;

    bool operator==(const ExecutionIdentity &) const = default;
};

[[nodiscard]] std::string execution_identity_digest(const ExecutionIdentity &id);

} // namespace ayther::minos
