#include "frame_digest.h"

#include "content_hash.h"
#include "long_path.h"
#include "protocol_header.h"

#include <algorithm>
#include <fstream>

namespace ayther::minos {
namespace {

constexpr std::array<std::uint8_t, 8> stream_magic{'M', 'N', 'D', 'S', 'G', '1', '0', '\0'};
constexpr std::uint32_t stream_version = 1U;
constexpr std::size_t megadrive_ram_bytes = 65536U;

void write_le16(std::vector<std::byte> &out, std::uint16_t v) {
    out.push_back(static_cast<std::byte>(v & 0xffU));
    out.push_back(static_cast<std::byte>((v >> 8U) & 0xffU));
}

void write_le32(std::vector<std::byte> &out, std::uint32_t v) {
    for (std::size_t i = 0; i < 4U; ++i)
        out.push_back(static_cast<std::byte>((v >> (i * 8U)) & 0xffU));
}

[[nodiscard]] std::uint16_t read_le16(std::span<const std::byte> bytes, std::size_t off) noexcept {
    return static_cast<std::uint16_t>(std::to_integer<std::uint16_t>(bytes[off]) |
                                      (std::to_integer<std::uint16_t>(bytes[off + 1U]) << 8U));
}

[[nodiscard]] std::uint32_t read_le32(std::span<const std::byte> bytes, std::size_t off) noexcept {
    std::uint32_t v{};
    for (std::size_t i = 0; i < 4U; ++i)
        v |= std::to_integer<std::uint32_t>(bytes[off + i]) << (i * 8U);
    return v;
}

[[nodiscard]] bool is_megadrive_system(std::string_view system) noexcept {
    return system == "megadrive" || system == "genesis";
}

} // namespace

std::optional<std::array<std::uint8_t, 32>>
compute_ram_digest(std::string_view system, std::string_view provider, std::string_view family,
                   std::span<const std::byte> ram, RamLayout layout) {
    if (!is_megadrive_system(system))
        return std::nullopt;
    if (provider != "tessera" && family != "gpgx")
        return std::nullopt;
    if (ram.size() < megadrive_ram_bytes)
        return std::nullopt;

    const auto region = ram.first(megadrive_ram_bytes);
    if (layout == RamLayout::big_endian_68000) {
        return identify_content(region).sha256;
    }
    std::vector<std::byte> normalized(megadrive_ram_bytes);
    for (std::size_t i = 0; i < megadrive_ram_bytes; i += 2U) {
        normalized[i] = region[i + 1U];
        normalized[i + 1U] = region[i];
    }
    return identify_content(normalized).sha256;
}

std::optional<std::array<std::uint8_t, 32>>
compute_video_digest(std::string_view system, std::string_view region, std::uint32_t width,
                     std::uint32_t height, std::uint32_t pitch_bytes, VideoPixelFormat format,
                     std::span<const std::byte> pixels) {
    if (!is_megadrive_system(system) || pixels.empty() || width == 0U || height == 0U)
        return std::nullopt;

    const std::size_t bpp =
        (format == VideoPixelFormat::xrgb8888 || format == VideoPixelFormat::rgba8) ? 4U : 2U;
    if (pitch_bytes < static_cast<std::size_t>(width) * bpp ||
        pixels.size() < static_cast<std::size_t>(pitch_bytes) * height) {
        return std::nullopt;
    }

    const std::uint32_t active_w = width >= 320U ? 320U : (width >= 256U ? 256U : 0U);
    const std::uint32_t active_h =
        (region == "pal" && height >= 240U) ? 240U : (height >= 224U ? 224U : 0U);
    if (active_w == 0U || active_h == 0U)
        return std::nullopt;

    const std::uint32_t offset_x = (width - active_w) / 2U;
    const std::uint32_t offset_y = (height - active_h) / 2U;

    ContentHasher hasher;
    std::vector<std::byte> header;
    header.reserve(8U);
    write_le32(header, active_w);
    write_le32(header, active_h);
    hasher.update(header);

    std::vector<std::byte> row_rgb(static_cast<std::size_t>(active_w) * 3U);
    for (std::uint32_t y = 0; y < active_h; ++y) {
        const std::size_t row_base = static_cast<std::size_t>(offset_y + y) * pitch_bytes;
        for (std::uint32_t x = 0; x < active_w; ++x) {
            const std::size_t px_off = row_base + static_cast<std::size_t>(offset_x + x) * bpp;
            std::uint8_t r4{};
            std::uint8_t g4{};
            std::uint8_t b4{};
            switch (format) {
            case VideoPixelFormat::rgb565: {
                const std::uint16_t p = read_le16(pixels, px_off);
                const auto r5 = static_cast<std::uint8_t>((p >> 11U) & 0x1fU);
                const auto g6 = static_cast<std::uint8_t>((p >> 5U) & 0x3fU);
                const auto b5 = static_cast<std::uint8_t>(p & 0x1fU);
                r4 = static_cast<std::uint8_t>(r5 >> 1U);
                g4 = static_cast<std::uint8_t>(g6 >> 2U);
                b4 = static_cast<std::uint8_t>(b5 >> 1U);
                break;
            }
            case VideoPixelFormat::rgb1555: {
                const std::uint16_t p = read_le16(pixels, px_off);
                r4 = static_cast<std::uint8_t>((p >> 11U) & 0x0fU);
                g4 = static_cast<std::uint8_t>((p >> 6U) & 0x0fU);
                b4 = static_cast<std::uint8_t>((p >> 1U) & 0x0fU);
                break;
            }
            case VideoPixelFormat::xrgb8888: {
                const auto b8 = std::to_integer<std::uint8_t>(pixels[px_off]);
                const auto g8 = std::to_integer<std::uint8_t>(pixels[px_off + 1U]);
                const auto r8 = std::to_integer<std::uint8_t>(pixels[px_off + 2U]);
                r4 = static_cast<std::uint8_t>(r8 >> 4U);
                g4 = static_cast<std::uint8_t>(g8 >> 4U);
                b4 = static_cast<std::uint8_t>(b8 >> 4U);
                break;
            }
            case VideoPixelFormat::rgba8: {
                const auto r8 = std::to_integer<std::uint8_t>(pixels[px_off]);
                const auto g8 = std::to_integer<std::uint8_t>(pixels[px_off + 1U]);
                const auto b8 = std::to_integer<std::uint8_t>(pixels[px_off + 2U]);
                r4 = static_cast<std::uint8_t>(r8 >> 4U);
                g4 = static_cast<std::uint8_t>(g8 >> 4U);
                b4 = static_cast<std::uint8_t>(b8 >> 4U);
                break;
            }
            }
            row_rgb[static_cast<std::size_t>(x) * 3U] = static_cast<std::byte>(r4);
            row_rgb[static_cast<std::size_t>(x) * 3U + 1U] = static_cast<std::byte>(g4);
            row_rgb[static_cast<std::size_t>(x) * 3U + 2U] = static_cast<std::byte>(b4);
        }
        hasher.update(row_rgb);
    }
    return hasher.finish().sha256;
}

std::vector<std::byte> encode_frame_digest_message(const FrameDigestRecord &record,
                                                   std::uint64_t sequence) {
    std::vector<std::byte> payload;
    payload.reserve(frame_digest_record_bytes);
    write_le32(payload, record.frame);
    write_le16(payload, record.inputs_mask);
    payload.push_back(static_cast<std::byte>(record.presence));
    for (const std::uint8_t b : record.video_sha256)
        payload.push_back(static_cast<std::byte>(b));
    for (const std::uint8_t b : record.ram_sha256)
        payload.push_back(static_cast<std::byte>(b));

    const auto hdr = encode_protocol_header(
        ProtocolHeader{MessageType::frame_digest, frame_digest_record_bytes, 2U, sequence});
    std::vector<std::byte> out;
    out.reserve(hdr.size() + payload.size());
    out.insert(out.end(), hdr.begin(), hdr.end());
    out.insert(out.end(), payload.begin(), payload.end());
    return out;
}

std::optional<FrameDigestRecord>
decode_frame_digest_message(std::span<const std::byte> message_bytes) {
    if (message_bytes.size() != protocol_header_bytes + frame_digest_record_bytes)
        return std::nullopt;
    const auto hdr = decode_protocol_header(message_bytes.first(protocol_header_bytes), 2U);
    if (hdr.error != HeaderError::none || hdr.header.type != MessageType::frame_digest ||
        hdr.header.payload_bytes != frame_digest_record_bytes) {
        return std::nullopt;
    }
    const auto payload = message_bytes.subspan(protocol_header_bytes);
    FrameDigestRecord rec;
    rec.frame = read_le32(payload, 0U);
    rec.inputs_mask = read_le16(payload, 4U);
    rec.presence = std::to_integer<std::uint8_t>(payload[6U]);
    for (std::size_t i = 0; i < 32U; ++i) {
        rec.video_sha256[i] = std::to_integer<std::uint8_t>(payload[7U + i]);
        rec.ram_sha256[i] = std::to_integer<std::uint8_t>(payload[39U + i]);
    }
    return rec;
}

std::filesystem::path frame_digests_stream_path(const std::filesystem::path &run_dir) {
    return run_dir / "frame-digests.bin";
}

std::optional<std::vector<FrameDigestRecord>>
read_frame_digest_stream(const std::filesystem::path &document_path) {
    const auto path = long_path(document_path);
    std::error_code ec;
    const auto size = std::filesystem::file_size(path, ec);
    if (ec || size < frame_digest_stream_header_bytes ||
        (size - frame_digest_stream_header_bytes) % frame_digest_record_bytes != 0U) {
        return std::nullopt;
    }
    std::ifstream in(path, std::ios::binary);
    if (!in)
        return std::nullopt;
    std::vector<std::byte> raw(static_cast<std::size_t>(size));
    if (!in.read(reinterpret_cast<char *>(raw.data()), static_cast<std::streamsize>(raw.size())))
        return std::nullopt;
    for (std::size_t i = 0; i < stream_magic.size(); ++i) {
        if (std::to_integer<std::uint8_t>(raw[i]) != stream_magic[i])
            return std::nullopt;
    }
    if (read_le32(raw, 8U) != stream_version || read_le32(raw, 12U) != frame_digest_record_bytes) {
        return std::nullopt;
    }
    const std::size_t count =
        (raw.size() - frame_digest_stream_header_bytes) / frame_digest_record_bytes;
    std::vector<FrameDigestRecord> out;
    out.reserve(count);
    for (std::size_t idx = 0; idx < count; ++idx) {
        const auto rec_span = std::span{raw}.subspan(frame_digest_stream_header_bytes +
                                                         idx * frame_digest_record_bytes,
                                                     frame_digest_record_bytes);
        FrameDigestRecord rec;
        rec.frame = read_le32(rec_span, 0U);
        rec.inputs_mask = read_le16(rec_span, 4U);
        rec.presence = std::to_integer<std::uint8_t>(rec_span[6U]);
        for (std::size_t i = 0; i < 32U; ++i) {
            rec.video_sha256[i] = std::to_integer<std::uint8_t>(rec_span[7U + i]);
            rec.ram_sha256[i] = std::to_integer<std::uint8_t>(rec_span[39U + i]);
        }
        out.push_back(std::move(rec));
    }
    return out;
}

} // namespace ayther::minos
