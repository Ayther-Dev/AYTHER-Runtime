#include "frame_digest.h"
#include "incremental_evidence.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <iostream>
#include <vector>

namespace {

int failures = 0;

void check(bool condition, const char *label) {
    if (!condition) {
        std::cerr << "FAIL: " << label << '\n';
        ++failures;
    }
}

void test_ram_digest_md507() {
    // T-AX-3: 64 KiB Mega Drive RAM in swapped16_le vs big_endian_68000 must match,
    // and unvalidated system/size returns unavailable (nullopt).
    std::vector<std::byte> ram_be(65536U, std::byte{0});
    std::vector<std::byte> ram_sw(65536U, std::byte{0});
    for (std::size_t i = 0; i < 65536U; i += 2U) {
        const auto hi = static_cast<std::byte>((i >> 8U) & 0xffU);
        const auto lo = static_cast<std::byte>(i & 0xffU);
        ram_be[i] = hi;
        ram_be[i + 1U] = lo;
        ram_sw[i] = lo;
        ram_sw[i + 1U] = hi;
    }
    const auto d_gpgx = ayther::minos::compute_ram_digest("megadrive", "libretro", "gpgx", ram_sw,
                                                          ayther::minos::RamLayout::swapped16_le);
    const auto d_tessera = ayther::minos::compute_ram_digest(
        "megadrive", "tessera", "tessera", ram_sw, ayther::minos::RamLayout::swapped16_le);
    const auto d_be = ayther::minos::compute_ram_digest("megadrive", "tessera", "tessera", ram_be,
                                                        ayther::minos::RamLayout::big_endian_68000);
    check(d_gpgx.has_value(), "d_gpgx");
    check(d_tessera.has_value(), "d_tessera");
    check(d_be.has_value(), "d_be");
    if (d_gpgx && d_tessera && d_be) {
        check(*d_gpgx == *d_tessera, "gpgx == tessera RAM digest");
        check(*d_gpgx == *d_be, "swapped16_le == big_endian_68000 RAM digest");
    }

    check(!ayther::minos::compute_ram_digest("unknown", "tessera", "tessera", ram_sw,
                                             ayther::minos::RamLayout::swapped16_le)
               .has_value(),
          "unknown system RAM unavailable");
    check(!ayther::minos::compute_ram_digest("megadrive", "tessera", "tessera",
                                             std::span{ram_sw}.first(1024U),
                                             ayther::minos::RamLayout::swapped16_le)
               .has_value(),
          "undersized RAM unavailable");
}

void test_video_digest_md508() {
    // T-AX-4: RGB565 and XRGB8888 (with and without borders) produce the exact same digest.
    constexpr std::uint32_t w = 320U;
    constexpr std::uint32_t h = 224U;
    constexpr std::uint32_t border_x = 16U;
    constexpr std::uint32_t border_y = 8U;
    const std::uint8_t r8 = 0x90U;
    const std::uint8_t g8 = 0x40U;
    const std::uint8_t b8 = 0xD0U;
    const std::uint16_t p565 =
        static_cast<std::uint16_t>(((r8 >> 3U) << 11U) | ((g8 >> 2U) << 5U) | (b8 >> 3U));

    std::vector<std::byte> buf565(static_cast<std::size_t>(w) * h * 2U);
    for (std::size_t i = 0; i < static_cast<std::size_t>(w) * h; ++i) {
        buf565[i * 2U] = static_cast<std::byte>(p565 & 0xffU);
        buf565[i * 2U + 1U] = static_cast<std::byte>((p565 >> 8U) & 0xffU);
    }

    const std::uint32_t bw = w + 2U * border_x;
    const std::uint32_t bh = h + 2U * border_y;
    std::vector<std::byte> buf8888(static_cast<std::size_t>(bw) * bh * 4U, std::byte{0});
    for (std::uint32_t y = 0; y < h; ++y) {
        for (std::uint32_t x = 0; x < w; ++x) {
            const std::size_t off =
                (static_cast<std::size_t>(y + border_y) * bw + (x + border_x)) * 4U;
            buf8888[off] = static_cast<std::byte>(b8);
            buf8888[off + 1U] = static_cast<std::byte>(g8);
            buf8888[off + 2U] = static_cast<std::byte>(r8);
            buf8888[off + 3U] = std::byte{0xff};
        }
    }

    const auto d565 = ayther::minos::compute_video_digest(
        "megadrive", "ntsc", w, h, w * 2U, ayther::minos::VideoPixelFormat::rgb565, buf565);
    const auto d8888 = ayther::minos::compute_video_digest(
        "megadrive", "ntsc", bw, bh, bw * 4U, ayther::minos::VideoPixelFormat::xrgb8888, buf8888);
    check(d565.has_value(), "d565");
    check(d8888.has_value(), "d8888");
    if (d565 && d8888) {
        check(*d565 == *d8888, "RGB565 == XRGB8888 with border");
    }

    check(!ayther::minos::compute_video_digest("megadrive", "ntsc", w, h, w * 2U,
                                               ayther::minos::VideoPixelFormat::rgb565, {})
               .has_value(),
          "empty pixels video unavailable");
    check(!ayther::minos::compute_video_digest("unknown", "ntsc", w, h, w * 2U,
                                               ayther::minos::VideoPixelFormat::rgb565, buf565)
               .has_value(),
          "unknown system video unavailable");
}

void test_message_and_stream_size_md509_md510() {
    ayther::minos::FrameDigestRecord rec;
    rec.frame = 42U;
    rec.inputs_mask = 0x1234U;
    rec.presence = ayther::minos::frame_digest_has_video | ayther::minos::frame_digest_has_ram;
    rec.video_sha256[0] = 0xAAU;
    rec.ram_sha256[31] = 0x55U;

    const auto msg = ayther::minos::encode_frame_digest_message(rec, 7U);
    const auto dec = ayther::minos::decode_frame_digest_message(msg);
    check(dec.has_value(), "decode_frame_digest_message");
    if (dec) {
        check(*dec == rec, "roundtrip FrameDigestRecord");
    }

    const std::size_t expected_54k = ayther::minos::frame_digest_stream_header_bytes +
                                     54000ULL * ayther::minos::frame_digest_record_bytes;
    check(expected_54k <= 38ULL * 1024ULL * 1024ULL / 10ULL, "54k frames <= 3.8 MiB");
}

} // namespace

int main() {
    test_ram_digest_md507();
    test_video_digest_md508();
    test_message_and_stream_size_md509_md510();
    if (failures != 0)
        return 1;
    std::cout << "minos_frame_digest_test passed\n";
    return 0;
}
