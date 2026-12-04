#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace ayther::minos::legacy {

enum class EvidenceFormatVersion {
    v1,
    v2,
    unsupported,
};

[[nodiscard]] EvidenceFormatVersion
classify_summary_version(std::int64_t major, std::optional<std::int64_t> minor) noexcept;

[[nodiscard]] EvidenceFormatVersion classify_aqf4_version(std::uint8_t major,
                                                          std::uint8_t minor) noexcept;

[[nodiscard]] EvidenceFormatVersion classify_pcm_block_version(std::uint16_t major,
                                                               std::uint16_t minor) noexcept;

[[nodiscard]] EvidenceFormatVersion
classify_pcm_metadata_version(std::int64_t major, std::optional<std::int64_t> minor) noexcept;

[[nodiscard]] std::string translate_identifier(std::string_view v1_identifier);

[[nodiscard]] std::string format_unsupported_version_diagnostic(std::string_view format_name,
                                                                std::string_view found,
                                                                std::string_view supported);

} // namespace ayther::minos::legacy
