#include "content_hash.h"
#include "pad_timeline.h"
#include "state_inspection.h"

#include <array>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <iostream>
#include <random>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace {

void append_le16(std::vector<std::byte> &out, std::uint16_t v) {
    out.push_back(static_cast<std::byte>(v & 0xffU));
    out.push_back(static_cast<std::byte>((v >> 8U) & 0xffU));
}

void append_le32(std::vector<std::byte> &out, std::uint32_t v) {
    for (std::size_t i = 0; i < 4U; ++i)
        out.push_back(static_cast<std::byte>((v >> (i * 8U)) & 0xffU));
}

void append_le64(std::vector<std::byte> &out, std::uint64_t v) {
    for (std::size_t i = 0; i < 8U; ++i)
        out.push_back(static_cast<std::byte>((v >> (i * 8U)) & 0xffU));
}

void append_ascii(std::vector<std::byte> &out, std::string_view s) {
    for (const char ch : s)
        out.push_back(static_cast<std::byte>(static_cast<unsigned char>(ch)));
}

void append_wire_field(std::vector<std::byte> &out, std::uint32_t tag, std::uint32_t type,
                       std::span<const std::byte> data) {
    append_le32(out, tag);
    append_le32(out, type);
    append_le64(out, data.size());
    out.insert(out.end(), data.begin(), data.end());
}

std::vector<std::byte> build_valid_tschk001_seed() {
    std::vector<std::byte> tsstate;
    append_ascii(tsstate, "TSSTATE1");
    std::vector<std::byte> codec;
    append_ascii(codec, "megadrive");
    append_wire_field(tsstate, 1U, 6U, codec);
    std::vector<std::byte> u32_1;
    append_le32(u32_1, 1U);
    std::vector<std::byte> u32_0;
    append_le32(u32_0, 0U);
    append_wire_field(tsstate, 2U, 1U, u32_1);
    append_wire_field(tsstate, 3U, 1U, u32_0);
    std::array<std::byte, 32> z32{};
    append_wire_field(tsstate, 4U, 5U, z32);
    append_wire_field(tsstate, 5U, 5U, z32);
    append_wire_field(tsstate, 6U, 5U, z32);
    std::vector<std::byte> u64_0;
    append_le64(u64_0, 0ULL);
    append_wire_field(tsstate, 7U, 3U, u64_0);
    append_wire_field(tsstate, 8U, 3U, u64_0);
    append_wire_field(tsstate, 9U, 8U, u64_0);
    append_wire_field(tsstate, 65536U, 11U, {});

    std::vector<std::byte> payload;
    append_wire_field(payload, 1U, 5U, tsstate);
    append_wire_field(payload, 2U, 5U, z32);
    append_wire_field(payload, 3U, 3U, u64_0);
    append_wire_field(payload, 4U, 3U, u64_0);
    append_wire_field(payload, 5U, 5U, z32);

    const auto sha = ayther::minos::identify_content(payload).sha256;
    std::vector<std::byte> tschk;
    append_ascii(tschk, "TSCHK001");
    append_le16(tschk, 1U);
    append_le16(tschk, 0U);
    append_le32(tschk, 64U);
    append_le64(tschk, 64ULL + payload.size());
    for (const std::uint8_t b : sha)
        tschk.push_back(static_cast<std::byte>(b));
    append_le32(tschk, 5U);
    append_le32(tschk, 0U);
    tschk.insert(tschk.end(), payload.begin(), payload.end());
    return tschk;
}

std::vector<std::byte> wrap_aythstat_v2_seed(std::span<const std::byte> payload) {
    std::vector<std::byte> out;
    append_ascii(out, "AYTHSTAT");
    append_le32(out, 2U);
    append_le16(out, 7U);
    append_ascii(out, "tessera");
    append_le32(out, 1U);
    append_le64(out, payload.size());
    std::uint32_t fnv = 2166136261U;
    for (const std::byte raw : payload) {
        fnv ^= std::to_integer<std::uint8_t>(raw);
        fnv *= 16777619U;
    }
    append_le32(out, fnv);
    out.insert(out.end(), payload.begin(), payload.end());
    return out;
}

void fuzz_timeline_grammar() {
    const std::vector<std::string> seeds{
        "timeline 2.0\nstart state tessera \"a.state\"\nstart state gpgx@1.7.4 \"b.state\"\nwait "
        "4f\n",
        "timeline 2.0\nstart power_on\npress a 2f\n",
        "start state foo.state\nwait 1f\n",
    };

    std::mt19937 rng(0x4D443431U);
    for (std::size_t iter = 0; iter < 2000U; ++iter) {
        std::string sample = seeds[iter % seeds.size()];
        const auto mode = iter % 4U;
        if (mode == 0U && !sample.empty()) {
            const std::size_t cut = rng() % sample.size();
            sample.resize(cut);
        } else if (mode == 1U && !sample.empty()) {
            const std::size_t flips = 1U + (rng() % 5U);
            for (std::size_t f = 0; f < flips; ++f) {
                sample[rng() % sample.size()] = static_cast<char>(rng() & 0xffU);
            }
        } else if (mode == 2U) {
            sample.insert(rng() % (sample.size() + 1U), " \"\\x00@invalid\" ");
        } else {
            const std::size_t len = rng() % 128U;
            sample.resize(len);
            for (std::size_t i = 0; i < len; ++i)
                sample[i] = static_cast<char>(rng() & 0xffU);
        }
        const auto parsed = ayther::minos::parse_pad_timeline(sample);
        if (parsed.error != ayther::minos::TimelineParseError::none) {
            assert(!ayther::minos::timeline_parse_error_code(parsed.error).empty());
        }
    }
}

void fuzz_state_readers() {
    const auto tschk = build_valid_tschk001_seed();
    const auto ayth = wrap_aythstat_v2_seed(tschk);
    const std::vector<std::vector<std::byte>> seeds{tschk, ayth};

    std::mt19937 rng(0x54534348U);
    for (std::size_t iter = 0; iter < 2000U; ++iter) {
        auto sample = seeds[iter % seeds.size()];
        const auto mode = iter % 4U;
        if (mode == 0U && !sample.empty()) {
            sample.resize(rng() % sample.size());
        } else if (mode == 1U && !sample.empty()) {
            const std::size_t flips = 1U + (rng() % 6U);
            for (std::size_t f = 0; f < flips; ++f) {
                sample[rng() % sample.size()] = static_cast<std::byte>(rng() & 0xffU);
            }
        } else if (mode == 2U && sample.size() > 16U) {
            // Mutate header lengths / field counts
            const std::size_t pos = rng() % (sample.size() - 4U);
            sample[pos] = std::byte{0xff};
            sample[pos + 1U] = std::byte{0xff};
        } else {
            const std::size_t len = rng() % 128U;
            sample.resize(len);
            for (std::size_t i = 0; i < len; ++i)
                sample[i] = static_cast<std::byte>(rng() & 0xffU);
        }
        const auto inspected = ayther::minos::inspect_state_bytes(sample);
        if (inspected.error != ayther::minos::StateInspectionError::none) {
            assert(!inspected.detail.empty());
        }
    }
}

} // namespace

int main() {
    fuzz_timeline_grammar();
    fuzz_state_readers();
    std::cout << "minos_grammar_state_fuzz_test passed (4000 mutations)\n";
    return 0;
}
