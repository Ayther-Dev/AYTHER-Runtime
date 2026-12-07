#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <string_view>

namespace ayther::minos {

inline constexpr std::size_t max_tessera_state_bytes = 64ULL * 1024ULL * 1024ULL;
inline constexpr std::size_t max_aythstat_header_bytes =
    8ULL + 4ULL + 2ULL + 32ULL + 4ULL + 8ULL + 4ULL;

enum class StateFamilyKind {
    libretro_undetermined,
    aythstat_v1_gpgx,
    aythstat_v2,
    tessera_checkpoint,
};

enum class StateInspectionError {
    none,
    io_error,
    empty_state,
    oversized_tessera_state,
    damaged_aythstat_header,
    unsupported_aythstat_version,
    damaged_tessera_checkpoint,
    unsupported_tessera_version,
    invalid_tessera_integrity,
};

struct TesseraCheckpointMetadata {
    std::uint16_t format_major{};
    std::uint16_t format_minor{};
    std::uint32_t header_bytes{};
    std::uint64_t total_bytes{};
    std::array<std::uint8_t, 32> trace_sha{};
    std::uint64_t trace_length{};
    std::uint64_t next_replay_frame{};
    std::array<std::uint8_t, 32> initial_sha{};

    std::string codec_id;
    std::uint32_t state_major{};
    std::uint32_t state_minor{};
    std::array<std::uint8_t, 32> content_sha{};
    std::array<std::uint8_t, 32> build_id{};
    std::array<std::uint8_t, 32> config_sha{};
    std::uint64_t completed_frames{};
    std::uint64_t logical_tick{};
};

struct StateInspectionResult {
    StateInspectionError error{StateInspectionError::none};
    StateFamilyKind kind{StateFamilyKind::libretro_undetermined};
    std::string family;
    std::uint32_t aythstat_version{};
    std::uint32_t determinism_contract{};
    std::size_t payload_offset{};
    std::size_t payload_size{};
    std::optional<TesseraCheckpointMetadata> tessera;
    std::string detail;
};

enum class StateCompatibilityError {
    none,
    invalid,
    version_unsupported,
    core_mismatch,
    requires_trace,
    rom_mismatch,
    build_mismatch,
    config_mismatch,
};

struct StateCompatibilityResult {
    StateCompatibilityError error{StateCompatibilityError::none};
    std::string state_family;
    std::string target_family;
    std::string detail;
};

[[nodiscard]] StateInspectionResult inspect_state_bytes(std::span<const std::byte> bytes);
[[nodiscard]] StateInspectionResult inspect_state_file(const std::filesystem::path &path);
[[nodiscard]] StateCompatibilityResult
check_state_against_probe(const StateInspectionResult &inspection, std::string_view target_provider,
                          std::string_view target_family, std::string_view binary_digest,
                          std::string_view config_digest,
                          std::optional<std::string_view> tessera_content_digest);
[[nodiscard]] std::string_view timeline_state_issue_code(StateCompatibilityError error) noexcept;
[[nodiscard]] std::string_view take_state_issue_code(StateCompatibilityError error) noexcept;

} // namespace ayther::minos
