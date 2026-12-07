#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

namespace ayther::minos {

inline constexpr std::uint8_t frame_digest_has_video = 0x01U;
inline constexpr std::uint8_t frame_digest_has_ram = 0x02U;
inline constexpr std::size_t frame_digest_record_bytes = 71U;
inline constexpr std::size_t frame_digest_stream_header_bytes = 16U;

enum class RamLayout {
    big_endian_68000,
    swapped16_le,
};

enum class VideoPixelFormat {
    rgb565,
    xrgb8888,
    rgba8,
    rgb1555,
};

struct FrameDigestRecord {
    std::uint32_t frame{};
    std::uint16_t inputs_mask{};
    std::uint8_t presence{};
    std::array<std::uint8_t, 32> video_sha256{};
    std::array<std::uint8_t, 32> ram_sha256{};

    bool operator==(const FrameDigestRecord &) const = default;
};

// MD-507 (RF-5.4, RNF-1, A-9): normalize system RAM and compute SHA-256.
// Returns nullopt (`unavailable`) if system/provider/region is unvalidated or undersized.
[[nodiscard]] std::optional<std::array<std::uint8_t, 32>>
compute_ram_digest(std::string_view system, std::string_view provider, std::string_view family,
                   std::span<const std::byte> ram, RamLayout layout);

// MD-508 (RF-5.4, RNF-1, A-9): crop active area, quantize to 4 bits/channel on Mega Drive,
// and compute SHA-256 of (active_w, active_h, quantized RGB).
[[nodiscard]] std::optional<std::array<std::uint8_t, 32>>
compute_video_digest(std::string_view system, std::string_view region, std::uint32_t width,
                     std::uint32_t height, std::uint32_t pitch_bytes, VideoPixelFormat format,
                     std::span<const std::byte> pixels);

// MD-509 (RF-5.4): encode/decode a `frame_digest` protocol message (MessageType::frame_digest).
[[nodiscard]] std::vector<std::byte> encode_frame_digest_message(const FrameDigestRecord &record,
                                                                 std::uint64_t sequence);
[[nodiscard]] std::optional<FrameDigestRecord>
decode_frame_digest_message(std::span<const std::byte> message_bytes);

// MD-510 (RF-5.8, RNF-3): binary stream `minos.digests 1.0` (`frame-digests.bin`).
[[nodiscard]] std::filesystem::path frame_digests_stream_path(const std::filesystem::path &run_dir);
[[nodiscard]] std::optional<std::vector<FrameDigestRecord>>
read_frame_digest_stream(const std::filesystem::path &path);

} // namespace ayther::minos
