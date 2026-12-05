#include "content_hash.h"
#include "state_inspection.h"

#include <array>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace {

void append_bytes(std::vector<std::byte> &out, std::span<const std::uint8_t> bytes) {
    for (const std::uint8_t b : bytes)
        out.push_back(static_cast<std::byte>(b));
}

void append_ascii(std::vector<std::byte> &out, std::string_view text) {
    for (const char ch : text)
        out.push_back(static_cast<std::byte>(static_cast<unsigned char>(ch)));
}

template <typename Integer> void append_le(std::vector<std::byte> &out, Integer value) {
    for (std::size_t i = 0; i < sizeof(Integer); ++i) {
        out.push_back(static_cast<std::byte>(value & 0xffU));
        value >>= 8U;
    }
}

void write_le_u16(std::vector<std::byte> &buf, std::size_t offset, std::uint16_t value) {
    buf[offset] = static_cast<std::byte>(value & 0xffU);
    buf[offset + 1U] = static_cast<std::byte>((value >> 8U) & 0xffU);
}

void write_le_u32(std::vector<std::byte> &buf, std::size_t offset, std::uint32_t value) {
    for (std::size_t i = 0; i < 4U; ++i)
        buf[offset + i] = static_cast<std::byte>((value >> (i * 8U)) & 0xffU);
}

void write_le_u64(std::vector<std::byte> &buf, std::size_t offset, std::uint64_t value) {
    for (std::size_t i = 0; i < 8U; ++i)
        buf[offset + i] = static_cast<std::byte>((value >> (i * 8U)) & 0xffU);
}

std::uint32_t fnv1a_32(std::span<const std::byte> bytes) {
    std::uint32_t value = 2166136261U;
    for (const std::byte raw : bytes) {
        value ^= std::to_integer<std::uint8_t>(raw);
        value *= 16777619U;
    }
    return value;
}

void append_wire_field(std::vector<std::byte> &out, std::uint32_t tag, std::uint32_t type,
                       std::span<const std::byte> data) {
    append_le<std::uint32_t>(out, tag);
    append_le<std::uint32_t>(out, type);
    append_le<std::uint64_t>(out, data.size());
    out.insert(out.end(), data.begin(), data.end());
}

void append_wire_u32(std::vector<std::byte> &out, std::uint32_t tag, std::uint32_t val) {
    std::vector<std::byte> buf;
    append_le<std::uint32_t>(buf, val);
    append_wire_field(out, tag, 1U, buf);
}

void append_wire_u64(std::vector<std::byte> &out, std::uint32_t tag, std::uint64_t val) {
    std::vector<std::byte> buf;
    append_le<std::uint64_t>(buf, val);
    append_wire_field(out, tag, 3U, buf);
}

std::array<std::uint8_t, 32> filled_sha(std::uint8_t seed) {
    std::array<std::uint8_t, 32> out{};
    for (std::size_t i = 0; i < out.size(); ++i)
        out[i] = static_cast<std::uint8_t>(seed + i);
    return out;
}

std::vector<std::byte> make_tsstate1(std::string_view codec, std::uint32_t major,
                                     std::uint32_t minor,
                                     const std::array<std::uint8_t, 32> &content_sha,
                                     const std::array<std::uint8_t, 32> &build_id,
                                     const std::array<std::uint8_t, 32> &config_sha) {
    std::vector<std::byte> out;
    append_ascii(out, "TSSTATE1");
    std::vector<std::byte> codec_bytes;
    append_ascii(codec_bytes, codec);
    append_wire_field(out, 1U, 6U, codec_bytes);
    append_wire_u32(out, 2U, major);
    append_wire_u32(out, 3U, minor);
    append_wire_field(out, 4U, 5U, std::as_bytes(std::span{content_sha}));
    append_wire_field(out, 5U, 5U, std::as_bytes(std::span{build_id}));
    append_wire_field(out, 6U, 5U, std::as_bytes(std::span{config_sha}));
    append_wire_u64(out, 7U, 120ULL);
    append_wire_u64(out, 8U, 240ULL);
    std::vector<std::byte> empty_array;
    append_le<std::uint64_t>(empty_array, 0ULL);
    append_wire_field(out, 9U, 8U, empty_array);
    std::vector<std::byte> empty_record;
    append_wire_field(out, 65536U, 11U, empty_record);
    return out;
}

std::vector<std::byte> make_tschk001(std::span<const std::byte> inner_state,
                                     std::uint64_t trace_length, std::uint64_t next_replay_frame,
                                     std::uint16_t major = 1U, std::uint16_t minor = 0U) {
    const auto trace_sha = filled_sha(0x10U);
    const auto initial_sha = filled_sha(0x40U);
    std::vector<std::byte> payload;
    append_wire_field(payload, 1U, 5U, inner_state);
    append_wire_field(payload, 2U, 5U, std::as_bytes(std::span{trace_sha}));
    append_wire_u64(payload, 3U, trace_length);
    append_wire_u64(payload, 4U, next_replay_frame);
    append_wire_field(payload, 5U, 5U, std::as_bytes(std::span{initial_sha}));

    const auto payload_sha = ayther::minos::identify_content(payload).sha256;
    std::vector<std::byte> out;
    append_ascii(out, "TSCHK001");
    append_le<std::uint16_t>(out, major);
    append_le<std::uint16_t>(out, minor);
    append_le<std::uint32_t>(out, 64U);
    append_le<std::uint64_t>(out, 64ULL + payload.size());
    append_bytes(out, payload_sha);
    append_le<std::uint32_t>(out, 5U);
    append_le<std::uint32_t>(out, 0U);
    out.insert(out.end(), payload.begin(), payload.end());
    return out;
}

std::vector<std::byte> wrap_aythstat_v1(std::span<const std::byte> payload) {
    std::vector<std::byte> out;
    append_ascii(out, "AYTHSTAT");
    append_le<std::uint32_t>(out, 1U);
    append_le<std::uint64_t>(out, payload.size());
    append_le<std::uint32_t>(out, fnv1a_32(payload));
    out.insert(out.end(), payload.begin(), payload.end());
    return out;
}

std::vector<std::byte> wrap_aythstat_v2(std::string_view emulator_id, std::uint32_t contract,
                                        std::span<const std::byte> payload) {
    std::vector<std::byte> out;
    append_ascii(out, "AYTHSTAT");
    append_le<std::uint32_t>(out, 2U);
    append_le<std::uint16_t>(out, static_cast<std::uint16_t>(emulator_id.size()));
    append_ascii(out, emulator_id);
    append_le<std::uint32_t>(out, contract);
    append_le<std::uint64_t>(out, payload.size());
    append_le<std::uint32_t>(out, fnv1a_32(payload));
    out.insert(out.end(), payload.begin(), payload.end());
    return out;
}

void test_classification_and_sidecar_ignored() {
    const auto temp_dir = std::filesystem::temp_directory_path() / "minos_state_inspection_test";
    std::filesystem::remove_all(temp_dir);
    std::filesystem::create_directories(temp_dir);

    const auto raw_path = temp_dir / "raw.state";
    const auto sidecar_path = temp_dir / "raw.state.emulator";
    {
        std::ofstream f(raw_path, std::ios::binary);
        f << "RAW_LIBRETRO_BYTES";
    }
    {
        std::ofstream f(sidecar_path, std::ios::binary);
        f << "tessera";
    }
    const auto raw_res = ayther::minos::inspect_state_file(raw_path);
    assert(raw_res.error == ayther::minos::StateInspectionError::none);
    assert(raw_res.kind == ayther::minos::StateFamilyKind::libretro_undetermined);
    assert(raw_res.family == "libretro_undetermined");

    std::vector<std::byte> dummy_payload{std::byte{0x01}, std::byte{0x02}, std::byte{0x03}};
    const auto v1_res = ayther::minos::inspect_state_bytes(wrap_aythstat_v1(dummy_payload));
    assert(v1_res.error == ayther::minos::StateInspectionError::none);
    assert(v1_res.kind == ayther::minos::StateFamilyKind::aythstat_v1_gpgx);
    assert(v1_res.family == "gpgx");

    const auto v2_gpgx =
        ayther::minos::inspect_state_bytes(wrap_aythstat_v2("gpgx", 1U, dummy_payload));
    assert(v2_gpgx.error == ayther::minos::StateInspectionError::none);
    assert(v2_gpgx.kind == ayther::minos::StateFamilyKind::aythstat_v2);
    assert(v2_gpgx.family == "gpgx");

    const auto bad_tessera_wrap =
        ayther::minos::inspect_state_bytes(wrap_aythstat_v2("tessera", 1U, dummy_payload));
    assert(bad_tessera_wrap.error ==
           ayther::minos::StateInspectionError::damaged_tessera_checkpoint);

    auto broken_checksum = wrap_aythstat_v2("gpgx", 1U, dummy_payload);
    broken_checksum.back() ^= std::byte{0xff};
    assert(ayther::minos::inspect_state_bytes(broken_checksum).error ==
           ayther::minos::StateInspectionError::damaged_aythstat_header);

    std::filesystem::remove_all(temp_dir);
}

void test_tschk001_and_tsstate1_metadata() {
    const auto content_sha = filled_sha(0xa0U);
    const auto build_id = filled_sha(0xb0U);
    const auto config_sha = filled_sha(0xc0U);
    const auto state = make_tsstate1("megadrive", 1U, 0U, content_sha, build_id, config_sha);
    const auto chk = make_tschk001(state, 5U, 120ULL);

    const auto raw_res = ayther::minos::inspect_state_bytes(chk);
    assert(raw_res.error == ayther::minos::StateInspectionError::none);
    assert(raw_res.kind == ayther::minos::StateFamilyKind::tessera_checkpoint);
    assert(raw_res.family == "tessera");
    assert(raw_res.tessera.has_value());
    assert(raw_res.tessera->codec_id == "megadrive");
    assert(raw_res.tessera->state_major == 1U);
    assert(raw_res.tessera->state_minor == 0U);
    assert(raw_res.tessera->content_sha == content_sha);
    assert(raw_res.tessera->build_id == build_id);
    assert(raw_res.tessera->config_sha == config_sha);
    assert(raw_res.tessera->trace_length == 5ULL);
    assert(raw_res.tessera->next_replay_frame == 120ULL);
    assert(raw_res.tessera->completed_frames == 120ULL);
    assert(raw_res.tessera->logical_tick == 240ULL);

    const auto wrapped = wrap_aythstat_v2("tessera", 1U, chk);
    const auto wrapped_res = ayther::minos::inspect_state_bytes(wrapped);
    assert(wrapped_res.error == ayther::minos::StateInspectionError::none);
    assert(wrapped_res.kind == ayther::minos::StateFamilyKind::aythstat_v2);
    assert(wrapped_res.family == "tessera");
    assert(wrapped_res.tessera.has_value());
    assert(wrapped_res.tessera->content_sha == content_sha);

    auto broken_sha = chk;
    broken_sha[24U] ^= std::byte{0x01};
    assert(ayther::minos::inspect_state_bytes(broken_sha).error ==
           ayther::minos::StateInspectionError::invalid_tessera_integrity);

    auto bad_major = chk;
    write_le_u16(bad_major, 8U, 2U);
    assert(ayther::minos::inspect_state_bytes(bad_major).error ==
           ayther::minos::StateInspectionError::unsupported_tessera_version);

    auto bad_len = chk;
    write_le_u64(bad_len, 16U, chk.size() + 1ULL);
    assert(ayther::minos::inspect_state_bytes(bad_len).error ==
           ayther::minos::StateInspectionError::damaged_tessera_checkpoint);

    auto bad_hdr = chk;
    write_le_u32(bad_hdr, 12U, 32U);
    assert(ayther::minos::inspect_state_bytes(bad_hdr).error ==
           ayther::minos::StateInspectionError::damaged_tessera_checkpoint);

    const auto bad_state_ver = make_tschk001(
        make_tsstate1("megadrive", 2U, 0U, content_sha, build_id, config_sha), 0U, 0U);
    assert(ayther::minos::inspect_state_bytes(bad_state_ver).error ==
           ayther::minos::StateInspectionError::unsupported_tessera_version);
}

void test_oversized_tessera_rejected_before_reading() {
    const auto temp_dir = std::filesystem::temp_directory_path() / "minos_state_oversize_test";
    std::filesystem::remove_all(temp_dir);
    std::filesystem::create_directories(temp_dir);

    const auto big_raw = temp_dir / "huge.tschk";
    {
        std::ofstream f(big_raw, std::ios::binary);
        f.write("TSCHK001", 8);
        std::vector<char> zeros(64 - 8, 0);
        f.write(zeros.data(), static_cast<std::streamsize>(zeros.size()));
        f.seekp(static_cast<std::streamoff>(ayther::minos::max_tessera_state_bytes));
        f.put('\0');
    }
    const auto res_raw = ayther::minos::inspect_state_file(big_raw);
    assert(res_raw.error == ayther::minos::StateInspectionError::oversized_tessera_state);

    const auto big_wrapped = temp_dir / "huge_wrapped.state";
    {
        std::vector<std::byte> hdr;
        append_ascii(hdr, "AYTHSTAT");
        append_le<std::uint32_t>(hdr, 2U);
        append_le<std::uint16_t>(hdr, 7U);
        append_ascii(hdr, "tessera");
        append_le<std::uint32_t>(hdr, 1U);
        append_le<std::uint64_t>(hdr, ayther::minos::max_tessera_state_bytes + 1ULL);
        append_le<std::uint32_t>(hdr, 0U);
        std::ofstream f(big_wrapped, std::ios::binary);
        f.write(reinterpret_cast<const char *>(hdr.data()),
                static_cast<std::streamsize>(hdr.size()));
        f.seekp(static_cast<std::streamoff>(ayther::minos::max_tessera_state_bytes + hdr.size()));
        f.put('\0');
    }
    const auto res_wrapped = ayther::minos::inspect_state_file(big_wrapped);
    assert(res_wrapped.error == ayther::minos::StateInspectionError::oversized_tessera_state);

    std::filesystem::remove_all(temp_dir);
}

std::string hex32(const std::array<std::uint8_t, 32> &bytes) {
    static constexpr std::string_view digits = "0123456789abcdef";
    std::string out;
    out.reserve(64U);
    for (const std::uint8_t b : bytes) {
        out.push_back(digits[(b >> 4U) & 0x0fU]);
        out.push_back(digits[b & 0x0fU]);
    }
    return out;
}

void test_check_state_against_probe() {
    const auto content_sha = filled_sha(0xa0U);
    const auto build_id = filled_sha(0xb0U);
    const auto config_sha = filled_sha(0xc0U);
    const auto other_sha = hex32(filled_sha(0x01U));

    const auto rom_hex = hex32(content_sha);
    const auto build_hex = hex32(build_id);
    const auto config_hex = hex32(config_sha);

    const auto state = make_tsstate1("megadrive", 1U, 0U, content_sha, build_id, config_sha);
    const auto valid_chk = make_tschk001(state, 0U, 0U);
    const auto valid_insp = ayther::minos::inspect_state_bytes(valid_chk);

    // Matching Tessera checkpoint
    assert(ayther::minos::check_state_against_probe(valid_insp, "tessera", "tessera", build_hex,
                                                    config_hex, rom_hex)
               .error == ayther::minos::StateCompatibilityError::none);

    // T-STATE-3: trace_length > 0 -> requires_trace
    const auto trace_insp = ayther::minos::inspect_state_bytes(make_tschk001(state, 3U, 0U));
    const auto trace_compat = ayther::minos::check_state_against_probe(
        trace_insp, "tessera", "tessera", build_hex, config_hex, rom_hex);
    assert(trace_compat.error == ayther::minos::StateCompatibilityError::requires_trace);
    assert(ayther::minos::timeline_state_issue_code(trace_compat.error) ==
           "timeline_state_requires_trace");

    // T-STATE-4: rom mismatch
    const auto rom_compat = ayther::minos::check_state_against_probe(
        valid_insp, "tessera", "tessera", build_hex, config_hex, other_sha);
    assert(rom_compat.error == ayther::minos::StateCompatibilityError::rom_mismatch);
    assert(ayther::minos::timeline_state_issue_code(rom_compat.error) ==
           "timeline_state_rom_mismatch");

    // T-STATE-5: build mismatch
    const auto build_compat = ayther::minos::check_state_against_probe(
        valid_insp, "tessera", "tessera", other_sha, config_hex, rom_hex);
    assert(build_compat.error == ayther::minos::StateCompatibilityError::build_mismatch);
    assert(ayther::minos::timeline_state_issue_code(build_compat.error) ==
           "timeline_state_build_mismatch");

    // T-STATE-6: config mismatch
    const auto config_compat = ayther::minos::check_state_against_probe(
        valid_insp, "tessera", "tessera", build_hex, other_sha, rom_hex);
    assert(config_compat.error == ayther::minos::StateCompatibilityError::config_mismatch);
    assert(ayther::minos::timeline_state_issue_code(config_compat.error) ==
           "timeline_state_config_mismatch");

    // T-STATE-7: Tessera checkpoint on gpgx -> core_mismatch
    const auto ts_on_gpgx = ayther::minos::check_state_against_probe(
        valid_insp, "libretro", "gpgx", build_hex, config_hex, std::nullopt);
    assert(ts_on_gpgx.error == ayther::minos::StateCompatibilityError::core_mismatch);
    assert(ayther::minos::timeline_state_issue_code(ts_on_gpgx.error) ==
           "timeline_state_core_mismatch");

    // T-STATE-7: raw libretro state on Tessera -> core_mismatch
    const std::vector<std::byte> raw_bytes{std::byte{0x01}, std::byte{0x02}};
    const auto raw_insp = ayther::minos::inspect_state_bytes(raw_bytes);
    const auto raw_on_ts = ayther::minos::check_state_against_probe(raw_insp, "tessera", "tessera",
                                                                    build_hex, config_hex, rom_hex);
    assert(raw_on_ts.error == ayther::minos::StateCompatibilityError::core_mismatch);
    assert(ayther::minos::timeline_state_issue_code(raw_on_ts.error) ==
           "timeline_state_core_mismatch");

    // Raw libretro state on gpgx -> allowed (libretro_undetermined)
    assert(ayther::minos::check_state_against_probe(raw_insp, "libretro", "gpgx", build_hex,
                                                    config_hex, std::nullopt)
               .error == ayther::minos::StateCompatibilityError::none);

    // AYTHSTAT v1 (gpgx) on picodrive -> core_mismatch
    const auto v1_insp = ayther::minos::inspect_state_bytes(wrap_aythstat_v1(raw_bytes));
    assert(ayther::minos::check_state_against_probe(v1_insp, "libretro", "picodrive", build_hex,
                                                    config_hex, std::nullopt)
               .error == ayther::minos::StateCompatibilityError::core_mismatch);
}

} // namespace

int main() {
    test_classification_and_sidecar_ignored();
    test_tschk001_and_tsstate1_metadata();
    test_oversized_tessera_rejected_before_reading();
    test_check_state_against_probe();
    std::cout << "minos_state_inspection_test passed\n";
    return 0;
}
