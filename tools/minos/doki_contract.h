#pragma once

#include "json_fields.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace ayther::minos {

enum class ValidationLevel { form, materials };

struct ValidationFieldResult {
    std::string id;
    std::optional<std::size_t> index;
    std::vector<std::string> codes;
    std::vector<std::string> diagnostics;
};

struct CacheableMaterial {
    std::string path;
    std::uint64_t size{};
    std::int64_t mtime{};
    std::string digest;
};

struct ValidationResult {
    std::string contract{"1.0"};
    std::uint64_t token{};
    bool ok{};
    std::vector<ValidationFieldResult> fields;
    std::vector<CacheableMaterial> cacheable_materials;
};

// Spec 012 (RF-2.3, plan §2.10): converts a `map<id, [string]>` JSON subtree (at `prefix`,
// e.g. `"request."` or `""`) into canonical CLI arguments (`--flag`, `value`).
[[nodiscard]] std::vector<std::string> request_map_to_cli_args(const JsonFields &fields,
                                                               std::string_view prefix);

// Runs `form` or `materials` validation against the JSON request map at `prefix`.
[[nodiscard]] ValidationResult run_validation(ValidationLevel level, std::uint64_t token,
                                              const JsonFields &fields, std::string_view prefix);

[[nodiscard]] std::string format_validation_result_json(const ValidationResult &result);
[[nodiscard]] std::string format_serve_validation_result_json(const ValidationResult &result);
[[nodiscard]] std::string process_serve_line(std::string_view line, std::string_view minos_version);
[[nodiscard]] std::string json_escape(std::string_view value);

} // namespace ayther::minos
