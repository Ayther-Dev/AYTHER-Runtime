#include "legacy/v1_reader.h"

#include "code_rename_table.h"

namespace ayther::minos::legacy {

EvidenceFormatVersion classify_summary_version(const std::int64_t major,
                                               const std::optional<std::int64_t> minor) noexcept {
    if (major == 2) {
        return (!minor || *minor == 0) ? EvidenceFormatVersion::v2
                                       : EvidenceFormatVersion::unsupported;
    }
    if (major == 1) {
        return (!minor || (*minor >= 0 && *minor <= 2)) ? EvidenceFormatVersion::v1
                                                        : EvidenceFormatVersion::unsupported;
    }
    return EvidenceFormatVersion::unsupported;
}

EvidenceFormatVersion classify_aqf4_version(const std::uint8_t major,
                                            const std::uint8_t minor) noexcept {
    if (major == 2U && minor == 0U) {
        return EvidenceFormatVersion::v2;
    }
    if (major == 1U && minor <= 4U) {
        return EvidenceFormatVersion::v1;
    }
    return EvidenceFormatVersion::unsupported;
}

EvidenceFormatVersion classify_pcm_block_version(const std::uint16_t major,
                                                 const std::uint16_t minor) noexcept {
    if (major == 2U && minor == 0U) {
        return EvidenceFormatVersion::v2;
    }
    if (major == 1U && minor == 0U) {
        return EvidenceFormatVersion::v1;
    }
    return EvidenceFormatVersion::unsupported;
}

EvidenceFormatVersion
classify_pcm_metadata_version(const std::int64_t major,
                              const std::optional<std::int64_t> minor) noexcept {
    if (major == 2) {
        return (minor && *minor == 0) ? EvidenceFormatVersion::v2
                                      : EvidenceFormatVersion::unsupported;
    }
    if (major == 1) {
        return (minor && *minor >= 0 && *minor <= 2) ? EvidenceFormatVersion::v1
                                                     : EvidenceFormatVersion::unsupported;
    }
    return EvidenceFormatVersion::unsupported;
}

std::string translate_identifier(const std::string_view v1_identifier) {
    return std::string{translate_legacy_code(v1_identifier)};
}

std::string format_unsupported_version_diagnostic(const std::string_view format_name,
                                                  const std::string_view found,
                                                  const std::string_view supported) {
    std::string line{"minos_diagnostic: evidence_version_unsupported format="};
    line.append(format_name);
    line.append(" found=");
    line.append(found);
    line.append(" supported=");
    line.append(supported);
    return line;
}

} // namespace ayther::minos::legacy
