#include "state_inspection.h"

#include "content_hash.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <fstream>
#include <limits>
#include <string_view>
#include <vector>

namespace ayther::minos {
namespace {

constexpr std::array<std::uint8_t, 8> aythstat_magic{'A', 'Y', 'T', 'H', 'S', 'T', 'A', 'T'};
constexpr std::array<std::uint8_t, 8> tschk_magic{'T', 'S', 'C', 'H', 'K', '0', '0', '1'};
constexpr std::array<std::uint8_t, 8> tsstate_magic{'T', 'S', 'S', 'T', 'A', 'T', 'E', '1'};

constexpr std::size_t aythstat_v1_header_size = 8U + 4U + 8U + 4U;
constexpr std::size_t aythstat_v2_fixed_size = 8U + 4U + 2U + 4U + 8U + 4U;
constexpr std::size_t aythstat_max_emulator_id = 32U;
constexpr std::size_t tschk_header_size = 64U;

constexpr std::uint32_t tessera_encoding_u32 = 1U;
constexpr std::uint32_t tessera_encoding_u64 = 3U;
constexpr std::uint32_t tessera_encoding_bytes = 5U;
constexpr std::uint32_t tessera_encoding_utf8 = 6U;
constexpr std::uint32_t tessera_encoding_array = 8U;
constexpr std::uint32_t tessera_encoding_record = 11U;

[[nodiscard]] std::uint8_t byte_at(std::span<const std::byte> bytes, std::size_t offset) noexcept {
    return std::to_integer<std::uint8_t>(bytes[offset]);
}

[[nodiscard]] bool starts_with_magic(std::span<const std::byte> bytes,
                                     const std::array<std::uint8_t, 8> &magic) noexcept {
    if (bytes.size() < magic.size())
        return false;
    for (std::size_t i = 0; i < magic.size(); ++i) {
        if (byte_at(bytes, i) != magic[i])
            return false;
    }
    return true;
}

template <typename Integer>
[[nodiscard]] Integer read_le(std::span<const std::byte> bytes, std::size_t offset) noexcept {
    Integer value{};
    for (std::size_t i = 0; i < sizeof(Integer); ++i) {
        value |= static_cast<Integer>(byte_at(bytes, offset + i)) << (i * 8U);
    }
    return value;
}

[[nodiscard]] bool printable_ascii(std::string_view value) noexcept {
    return std::all_of(value.begin(), value.end(),
                       [](const char ch) { return ch >= 0x20 && ch <= 0x7e; });
}

[[nodiscard]] std::uint32_t fnv1a_32(std::span<const std::byte> bytes) noexcept {
    std::uint32_t value = 2166136261U;
    for (const std::byte raw : bytes) {
        value ^= std::to_integer<std::uint8_t>(raw);
        value *= 16777619U;
    }
    return value;
}

[[nodiscard]] std::array<std::uint8_t, 32> copy_sha(std::span<const std::byte> bytes) noexcept {
    std::array<std::uint8_t, 32> out{};
    for (std::size_t i = 0; i < 32U; ++i)
        out[i] = byte_at(bytes, i);
    return out;
}

struct WireField {
    std::uint32_t tag{};
    std::uint32_t type{};
    std::span<const std::byte> data;
};

[[nodiscard]] bool parse_wire_record(std::span<const std::byte> bytes,
                                     std::vector<WireField> &fields) {
    fields.clear();
    std::uint32_t previous_tag{};
    while (!bytes.empty()) {
        if (bytes.size() < 16U)
            return false;
        const auto tag = read_le<std::uint32_t>(bytes, 0U);
        const auto type = read_le<std::uint32_t>(bytes, 4U);
        const auto length = read_le<std::uint64_t>(bytes, 8U);
        if (tag <= previous_tag || type < 1U || type > 11U || length > bytes.size() - 16U)
            return false;
        fields.push_back({tag, type, bytes.subspan(16U, static_cast<std::size_t>(length))});
        previous_tag = tag;
        bytes = bytes.subspan(16U + static_cast<std::size_t>(length));
    }
    return true;
}

[[nodiscard]] std::optional<std::span<const std::byte>>
wire_field(const std::vector<WireField> &fields, std::size_t index, std::uint32_t tag,
           std::uint32_t type, std::optional<std::size_t> exact_size = std::nullopt) noexcept {
    if (index >= fields.size())
        return std::nullopt;
    const auto &f = fields[index];
    if (f.tag != tag || f.type != type)
        return std::nullopt;
    if (exact_size.has_value() && f.data.size() != *exact_size)
        return std::nullopt;
    return f.data;
}

[[nodiscard]] StateInspectionResult inspect_tessera_checkpoint(std::span<const std::byte> bytes,
                                                               StateFamilyKind kind,
                                                               std::uint32_t aythstat_version,
                                                               std::uint32_t determinism_contract) {
    StateInspectionResult result;
    result.kind = kind;
    result.family = "tessera";
    result.aythstat_version = aythstat_version;
    result.determinism_contract = determinism_contract;

    if (bytes.size() > max_tessera_state_bytes) {
        result.error = StateInspectionError::oversized_tessera_state;
        result.detail = "Tessera checkpoint exceeds 64 MiB limit";
        return result;
    }
    if (bytes.size() < tschk_header_size || !starts_with_magic(bytes, tschk_magic)) {
        result.error = StateInspectionError::damaged_tessera_checkpoint;
        result.detail = "Missing or truncated TSCHK001 header";
        return result;
    }

    const auto major = read_le<std::uint16_t>(bytes, 8U);
    const auto minor = read_le<std::uint16_t>(bytes, 10U);
    if (major != 1U || minor != 0U) {
        result.error = StateInspectionError::unsupported_tessera_version;
        result.detail = "Unsupported TSCHK001 format version";
        return result;
    }

    const auto header_bytes = read_le<std::uint32_t>(bytes, 12U);
    const auto total_bytes = read_le<std::uint64_t>(bytes, 16U);
    const auto field_count = read_le<std::uint32_t>(bytes, 56U);
    const auto reserved = read_le<std::uint32_t>(bytes, 60U);
    if (header_bytes != tschk_header_size || total_bytes != bytes.size() || field_count != 5U ||
        reserved != 0U) {
        result.error = StateInspectionError::damaged_tessera_checkpoint;
        result.detail = "Inconsistent TSCHK001 header lengths or field count";
        return result;
    }

    const auto expected_sha = copy_sha(bytes.subspan(24U, 32U));
    const auto payload = bytes.subspan(tschk_header_size);
    const auto actual_sha = identify_content(payload).sha256;
    if (expected_sha != actual_sha) {
        result.error = StateInspectionError::invalid_tessera_integrity;
        result.detail = "TSCHK001 payload SHA-256 mismatch";
        return result;
    }

    std::vector<WireField> chk_fields;
    if (!parse_wire_record(payload, chk_fields) || chk_fields.size() != 5U) {
        result.error = StateInspectionError::damaged_tessera_checkpoint;
        result.detail = "Malformed TSCHK001 payload record";
        return result;
    }

    const auto inner_state = wire_field(chk_fields, 0U, 1U, tessera_encoding_bytes);
    const auto trace_sha = wire_field(chk_fields, 1U, 2U, tessera_encoding_bytes, 32U);
    const auto trace_length = wire_field(chk_fields, 2U, 3U, tessera_encoding_u64, 8U);
    const auto next_replay_frame = wire_field(chk_fields, 3U, 4U, tessera_encoding_u64, 8U);
    const auto initial_sha = wire_field(chk_fields, 4U, 5U, tessera_encoding_bytes, 32U);
    if (!inner_state || inner_state->empty() || !trace_sha || !trace_length || !next_replay_frame ||
        !initial_sha) {
        result.error = StateInspectionError::damaged_tessera_checkpoint;
        result.detail = "Invalid TSCHK001 trace or state fields";
        return result;
    }

    if (inner_state->size() < tsstate_magic.size() ||
        !starts_with_magic(*inner_state, tsstate_magic)) {
        result.error = StateInspectionError::damaged_tessera_checkpoint;
        result.detail = "Missing or truncated TSSTATE1 header";
        return result;
    }

    std::vector<WireField> state_fields;
    if (!parse_wire_record(inner_state->subspan(tsstate_magic.size()), state_fields) ||
        state_fields.size() != 10U) {
        result.error = StateInspectionError::damaged_tessera_checkpoint;
        result.detail = "Malformed TSSTATE1 record";
        return result;
    }

    const auto codec = wire_field(state_fields, 0U, 1U, tessera_encoding_utf8);
    const auto state_major = wire_field(state_fields, 1U, 2U, tessera_encoding_u32, 4U);
    const auto state_minor = wire_field(state_fields, 2U, 3U, tessera_encoding_u32, 4U);
    const auto content_sha = wire_field(state_fields, 3U, 4U, tessera_encoding_bytes, 32U);
    const auto build_id = wire_field(state_fields, 4U, 5U, tessera_encoding_bytes, 32U);
    const auto config_sha = wire_field(state_fields, 5U, 6U, tessera_encoding_bytes, 32U);
    const auto completed_frames = wire_field(state_fields, 6U, 7U, tessera_encoding_u64, 8U);
    const auto logical_tick = wire_field(state_fields, 7U, 8U, tessera_encoding_u64, 8U);
    const auto inputs = wire_field(state_fields, 8U, 9U, tessera_encoding_array);
    const auto machine = wire_field(state_fields, 9U, 65536U, tessera_encoding_record);
    if (!codec || codec->empty() || !state_major || !state_minor || !content_sha || !build_id ||
        !config_sha || !completed_frames || !logical_tick || !inputs || inputs->size() < 8U ||
        !machine) {
        result.error = StateInspectionError::damaged_tessera_checkpoint;
        result.detail = "Invalid TSSTATE1 fields";
        return result;
    }

    const auto s_major = read_le<std::uint32_t>(*state_major, 0U);
    const auto s_minor = read_le<std::uint32_t>(*state_minor, 0U);
    if (s_major != 1U || s_minor != 0U) {
        result.error = StateInspectionError::unsupported_tessera_version;
        result.detail = "Unsupported TSSTATE1 format version";
        return result;
    }

    TesseraCheckpointMetadata meta;
    meta.format_major = major;
    meta.format_minor = minor;
    meta.header_bytes = header_bytes;
    meta.total_bytes = total_bytes;
    meta.trace_sha = copy_sha(*trace_sha);
    meta.trace_length = read_le<std::uint64_t>(*trace_length, 0U);
    meta.next_replay_frame = read_le<std::uint64_t>(*next_replay_frame, 0U);
    meta.initial_sha = copy_sha(*initial_sha);
    meta.codec_id.assign(reinterpret_cast<const char *>(codec->data()), codec->size());
    meta.state_major = s_major;
    meta.state_minor = s_minor;
    meta.content_sha = copy_sha(*content_sha);
    meta.build_id = copy_sha(*build_id);
    meta.config_sha = copy_sha(*config_sha);
    meta.completed_frames = read_le<std::uint64_t>(*completed_frames, 0U);
    meta.logical_tick = read_le<std::uint64_t>(*logical_tick, 0U);
    result.tessera = std::move(meta);
    return result;
}

} // namespace

StateInspectionResult inspect_state_bytes(std::span<const std::byte> bytes) {
    if (bytes.empty()) {
        return {StateInspectionError::empty_state,
                StateFamilyKind::libretro_undetermined,
                {},
                0U,
                0U,
                std::nullopt,
                "State payload is empty"};
    }

    if (starts_with_magic(bytes, aythstat_magic)) {
        if (bytes.size() < aythstat_magic.size() + sizeof(std::uint32_t)) {
            return {StateInspectionError::damaged_aythstat_header,
                    StateFamilyKind::aythstat_v1_gpgx,
                    {},
                    0U,
                    0U,
                    std::nullopt,
                    "Truncated AYTHSTAT header"};
        }
        const auto version = read_le<std::uint32_t>(bytes, aythstat_magic.size());
        if (version != 1U && version != 2U) {
            return {StateInspectionError::unsupported_aythstat_version,
                    StateFamilyKind::aythstat_v2,
                    {},
                    version,
                    0U,
                    std::nullopt,
                    "Unsupported AYTHSTAT version"};
        }
        if (version == 1U) {
            if (bytes.size() < aythstat_v1_header_size) {
                return {StateInspectionError::damaged_aythstat_header,
                        StateFamilyKind::aythstat_v1_gpgx,
                        "gpgx",
                        1U,
                        0U,
                        std::nullopt,
                        "Truncated AYTHSTAT v1 header"};
            }
            const auto payload_size = read_le<std::uint64_t>(bytes, 12U);
            const auto expected_checksum = read_le<std::uint32_t>(bytes, 20U);
            if (payload_size == 0U || payload_size != bytes.size() - aythstat_v1_header_size) {
                return {StateInspectionError::damaged_aythstat_header,
                        StateFamilyKind::aythstat_v1_gpgx,
                        "gpgx",
                        1U,
                        0U,
                        std::nullopt,
                        "Invalid AYTHSTAT v1 payload length"};
            }
            const auto payload = bytes.subspan(aythstat_v1_header_size);
            if (fnv1a_32(payload) != expected_checksum) {
                return {StateInspectionError::damaged_aythstat_header,
                        StateFamilyKind::aythstat_v1_gpgx,
                        "gpgx",
                        1U,
                        0U,
                        std::nullopt,
                        "AYTHSTAT v1 checksum mismatch"};
            }
            return {StateInspectionError::none,
                    StateFamilyKind::aythstat_v1_gpgx,
                    "gpgx",
                    1U,
                    0U,
                    std::nullopt,
                    {}};
        }

        if (bytes.size() < aythstat_v2_fixed_size) {
            return {StateInspectionError::damaged_aythstat_header,
                    StateFamilyKind::aythstat_v2,
                    {},
                    2U,
                    0U,
                    std::nullopt,
                    "Truncated AYTHSTAT v2 header"};
        }
        const auto id_size = read_le<std::uint16_t>(bytes, 12U);
        if (id_size == 0U || id_size > aythstat_max_emulator_id ||
            bytes.size() < aythstat_v2_fixed_size + id_size) {
            return {StateInspectionError::damaged_aythstat_header,
                    StateFamilyKind::aythstat_v2,
                    {},
                    2U,
                    0U,
                    std::nullopt,
                    "Invalid AYTHSTAT v2 emulator_id length"};
        }
        std::string emulator_id(reinterpret_cast<const char *>(bytes.data() + 14U), id_size);
        if (!printable_ascii(emulator_id)) {
            return {StateInspectionError::damaged_aythstat_header,
                    StateFamilyKind::aythstat_v2,
                    {},
                    2U,
                    0U,
                    std::nullopt,
                    "Non-printable AYTHSTAT v2 emulator_id"};
        }
        std::size_t offset = 14U + id_size;
        const auto contract = read_le<std::uint32_t>(bytes, offset);
        offset += sizeof(std::uint32_t);
        const auto payload_size = read_le<std::uint64_t>(bytes, offset);
        offset += sizeof(std::uint64_t);
        const auto expected_checksum = read_le<std::uint32_t>(bytes, offset);
        offset += sizeof(std::uint32_t);
        if (payload_size == 0U || payload_size != bytes.size() - offset) {
            return {StateInspectionError::damaged_aythstat_header,
                    StateFamilyKind::aythstat_v2,
                    std::move(emulator_id),
                    2U,
                    contract,
                    std::nullopt,
                    "Invalid AYTHSTAT v2 payload length"};
        }
        const auto payload = bytes.subspan(offset);
        if (fnv1a_32(payload) != expected_checksum) {
            return {StateInspectionError::damaged_aythstat_header,
                    StateFamilyKind::aythstat_v2,
                    std::move(emulator_id),
                    2U,
                    contract,
                    std::nullopt,
                    "AYTHSTAT v2 checksum mismatch"};
        }
        if (emulator_id == "tessera") {
            return inspect_tessera_checkpoint(payload, StateFamilyKind::aythstat_v2, 2U, contract);
        }
        return {StateInspectionError::none,
                StateFamilyKind::aythstat_v2,
                std::move(emulator_id),
                2U,
                contract,
                std::nullopt,
                {}};
    }

    if (starts_with_magic(bytes, tschk_magic)) {
        return inspect_tessera_checkpoint(bytes, StateFamilyKind::tessera_checkpoint, 0U, 0U);
    }

    return {StateInspectionError::none,
            StateFamilyKind::libretro_undetermined,
            "libretro_undetermined",
            0U,
            0U,
            std::nullopt,
            {}};
}

StateInspectionResult inspect_state_file(const std::filesystem::path &path) {
    std::error_code ec;
    const auto file_size = std::filesystem::file_size(path, ec);
    if (ec) {
        return {StateInspectionError::io_error,
                StateFamilyKind::libretro_undetermined,
                {},
                0U,
                0U,
                std::nullopt,
                ec.message()};
    }
    if (file_size == 0U) {
        return {StateInspectionError::empty_state,
                StateFamilyKind::libretro_undetermined,
                {},
                0U,
                0U,
                std::nullopt,
                "State file is empty"};
    }
    if (file_size > static_cast<std::uintmax_t>(std::numeric_limits<std::streamsize>::max())) {
        return {StateInspectionError::oversized_tessera_state,
                StateFamilyKind::libretro_undetermined,
                {},
                0U,
                0U,
                std::nullopt,
                "State file exceeds streamsize limit"};
    }

    std::ifstream input(path, std::ios::binary);
    if (!input) {
        return {StateInspectionError::io_error,
                StateFamilyKind::libretro_undetermined,
                {},
                0U,
                0U,
                std::nullopt,
                "Could not open state file"};
    }

    const std::size_t probe_size =
        static_cast<std::size_t>(std::min<std::uintmax_t>(file_size, max_aythstat_header_bytes));
    std::vector<std::byte> probe_bytes(probe_size);
    if (!input.read(reinterpret_cast<char *>(probe_bytes.data()),
                    static_cast<std::streamsize>(probe_size))) {
        return {StateInspectionError::io_error,
                StateFamilyKind::libretro_undetermined,
                {},
                0U,
                0U,
                std::nullopt,
                "Could not read state file header"};
    }

    const std::span<const std::byte> probe_span{probe_bytes};
    if (starts_with_magic(probe_span, tschk_magic) && file_size > max_tessera_state_bytes) {
        return {StateInspectionError::oversized_tessera_state,
                StateFamilyKind::tessera_checkpoint,
                "tessera",
                0U,
                0U,
                std::nullopt,
                "Tessera checkpoint file exceeds 64 MiB limit"};
    }
    if (starts_with_magic(probe_span, aythstat_magic) &&
        probe_span.size() >= aythstat_v2_fixed_size &&
        read_le<std::uint32_t>(probe_span, 8U) == 2U) {
        const auto id_size = read_le<std::uint16_t>(probe_span, 12U);
        if (id_size > 0U && id_size <= aythstat_max_emulator_id &&
            probe_span.size() >= aythstat_v2_fixed_size + id_size) {
            const std::string_view emulator_id(
                reinterpret_cast<const char *>(probe_bytes.data() + 14U), id_size);
            if (emulator_id == "tessera") {
                const auto payload_size = read_le<std::uint64_t>(probe_span, 14U + id_size + 4U);
                if (payload_size > max_tessera_state_bytes ||
                    file_size > max_tessera_state_bytes + aythstat_v2_fixed_size + id_size) {
                    return {StateInspectionError::oversized_tessera_state,
                            StateFamilyKind::aythstat_v2,
                            "tessera",
                            2U,
                            0U,
                            std::nullopt,
                            "Wrapped Tessera checkpoint exceeds 64 MiB limit"};
                }
            }
        }
    }

    std::vector<std::byte> all_bytes(static_cast<std::size_t>(file_size));
    std::copy(probe_bytes.begin(), probe_bytes.end(), all_bytes.begin());
    const std::size_t remaining = all_bytes.size() - probe_size;
    if (remaining > 0U) {
        if (!input.read(reinterpret_cast<char *>(all_bytes.data() + probe_size),
                        static_cast<std::streamsize>(remaining)) ||
            input.peek() != std::ifstream::traits_type::eof()) {
            return {StateInspectionError::io_error,
                    StateFamilyKind::libretro_undetermined,
                    {},
                    0U,
                    0U,
                    std::nullopt,
                    "Could not read complete state file"};
        }
    }
    return inspect_state_bytes(all_bytes);
}

} // namespace ayther::minos
