#pragma once

#include "json_fields.h"

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <istream>
#include <mutex>
#include <optional>
#include <ostream>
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

// Spec 012 (MD-206, RF-2.3, RF-2.4): stateful `minos serve` session supporting
// material caching by (path, size, mtime), cooperative cancellation (<= 100 ms),
// and `launch` (invoking `minos check` with the exact same CLI arguments).
class ServeSession final {
  public:
    using MaterialValidator =
        std::function<ValidationResult(ValidationLevel, std::uint64_t, const JsonFields &,
                                       std::string_view, const std::atomic<bool> &)>;
    using CheckLauncher = std::function<int(const std::vector<std::string> &)>;

    ServeSession(std::string minos_version, std::filesystem::path minos_executable = {},
                 MaterialValidator custom_validator = {}, CheckLauncher custom_launcher = {});

    void run(std::istream &input, std::ostream &output);
    [[nodiscard]] std::size_t material_read_count() const noexcept;

  private:
    struct CachedValidation {
        std::vector<std::string> canonical_args;
        std::vector<CacheableMaterial> materials;
        ValidationResult result;
    };

    std::string minos_version_;
    std::filesystem::path minos_executable_;
    MaterialValidator validator_;
    CheckLauncher launcher_;
    mutable std::mutex cache_mutex_;
    std::vector<CachedValidation> cache_;
    std::atomic<std::size_t> material_reads_{0};
};

} // namespace ayther::minos
