#include "native_session_config.h"
#include "recording_header.h"

#include <ayther/ayther_recording.h>
#include <ayther/ayther_session.h>
#include <ayther/engine/native_emulation.hpp>
#include <zstd.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace qa = ayther::minos;

namespace {

void require(const bool condition, const std::string_view message) {
    if (!condition) {
        throw std::runtime_error{std::string{message}};
    }
}

void write_be16(std::vector<std::uint8_t> &rom, const std::size_t offset, const std::uint16_t val) {
    rom[offset] = static_cast<std::uint8_t>((val >> 8U) & 0xffU);
    rom[offset + 1U] = static_cast<std::uint8_t>(val & 0xffU);
}

void write_be32(std::vector<std::uint8_t> &rom, const std::size_t offset, const std::uint32_t val) {
    rom[offset] = static_cast<std::uint8_t>((val >> 24U) & 0xffU);
    rom[offset + 1U] = static_cast<std::uint8_t>((val >> 16U) & 0xffU);
    rom[offset + 2U] = static_cast<std::uint8_t>((val >> 8U) & 0xffU);
    rom[offset + 3U] = static_cast<std::uint8_t>(val & 0xffU);
}

// Builds a minimal deterministic 32 KiB Mega Drive ROM (MIT, synthetic CI material for MD-004).
// The 68000 entry at 0x0200 writes a valid YM2612 Channel 0 key-on sequence, reads Controller 1
// (0xA10003) into Work RAM (0xFF0000), and loops deterministically.
std::vector<std::uint8_t> build_synthetic_megadrive_rom() {
    std::vector<std::uint8_t> rom(32768U, 0x00U);
    write_be32(rom, 0x0000U, 0x00FFFFFEU); // Initial SSP
    write_be32(rom, 0x0004U, 0x00000200U); // Initial PC
    for (std::size_t vec = 0x0008U; vec < 0x0100U; vec += 4U) {
        write_be32(rom, vec, 0x00000280U);
    }

    constexpr std::string_view sega_header = "SEGA MEGA DRIVE ";
    std::memcpy(rom.data() + 0x0100U, sega_header.data(), sega_header.size());
    constexpr std::string_view copyright = "(C)AYTHER 2026  ";
    std::memcpy(rom.data() + 0x0110U, copyright.data(), copyright.size());
    constexpr std::string_view title = "AYTHER MD004 SYNTHETIC QA                       ";
    std::memcpy(rom.data() + 0x0120U, title.data(), 48U);
    std::memcpy(rom.data() + 0x0150U, title.data(), 48U);
    constexpr std::string_view serial = "GM MD004-0000   ";
    std::memcpy(rom.data() + 0x0180U, serial.data(), 16U);
    write_be32(rom, 0x01A0U, 0x00000000U); // ROM start
    write_be32(rom, 0x01A4U, 0x00007FFFU); // ROM end (32 KiB - 1)
    write_be32(rom, 0x01A8U, 0x00FF0000U); // RAM start
    write_be32(rom, 0x01ACU, 0x00FFFFFFU); // RAM end
    constexpr std::string_view region = "JUE             ";
    std::memcpy(rom.data() + 0x01F0U, region.data(), 16U);

    // 0x0200: 68000 program
    std::size_t pc = 0x0200U;
    auto emit16 = [&](const std::uint16_t word) {
        write_be16(rom, pc, word);
        pc += 2U;
    };
    auto emit32 = [&](const std::uint32_t dword) {
        write_be32(rom, pc, dword);
        pc += 4U;
    };
    // movea.l #$00A04000, a0  (YM2612 base)
    emit16(0x207CU);
    emit32(0x00A04000U);
    auto ym_write = [&](const std::uint8_t reg, const std::uint8_t val) {
        // move.b #reg, (a0)
        emit16(0x10BCU);
        emit16(reg);
        // move.b #val, 1(a0)
        emit16(0x117CU);
        emit16(val);
        emit16(0x0001U);
    };
    ym_write(0xB0U, 0x00U);
    ym_write(0x30U, 0x71U);
    ym_write(0x40U, 0x23U);
    ym_write(0x50U, 0x1FU);
    ym_write(0x80U, 0x0FU);
    ym_write(0xA4U, 0x22U);
    ym_write(0xA0U, 0x69U);
    ym_write(0x28U, 0xF0U); // Key-on ch 0
    // loop: move.b $00A10003.l, $00FF0000.l
    emit16(0x13F9U);
    emit32(0x00A10003U);
    emit32(0x00FF0000U);
    // bra.s -12 (back to loop)
    emit16(0x60F4U);

    // 0x0280: rte
    write_be16(rom, 0x0280U, 0x4E73U);
    return rom;
}

void write_file(const std::filesystem::path &path, const void *data, const std::size_t size) {
    if (path.has_parent_path()) {
        std::filesystem::create_directories(path.parent_path());
    }
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    require(static_cast<bool>(out), "cannot_open_output_file");
    out.write(static_cast<const char *>(data), static_cast<std::streamsize>(size));
    out.flush();
    require(static_cast<bool>(out), "cannot_write_output_file");
}

} // namespace

int main(const int argc, const char *const argv[]) {
    try {
        require(argc == 2, "usage: minos_tessera_md004_fixture <output-dir>");
        const std::filesystem::path out_dir{argv[1]};
        std::filesystem::create_directories(out_dir);

        const auto rom = build_synthetic_megadrive_rom();
        const auto rom_path = out_dir / "md004-synthetic.md";
        write_file(rom_path, rom.data(), rom.size());

        auto prepared = ayther::runtime::megadrive_session_config(rom, {}, 0);
        require(prepared.ok,
                "megadrive_session_config_failed: " + prepared.reason + " (" + prepared.message +
                    ")");

        ayther::AytherSession::Config cfg;
        cfg.provider = ayther::EmulationProvider::tessera_native;
        cfg.native_config = std::move(prepared.config);
        cfg.enable_audio = true;

        auto created = ayther::AytherSession::create(cfg);
        require(static_cast<bool>(created) && created.value.has_value() && *created.value != nullptr,
                "tessera_session_create_failed");
        auto session = std::move(*created.value);

        std::vector<std::uint8_t> initial_state;
        require(static_cast<bool>(session->serialize(initial_state)),
                "tessera_serialize_initial_state_failed");
        require(!initial_state.empty(), "tessera_initial_state_empty");
        write_file(out_dir / "md004-tessera.state", initial_state.data(), initial_state.size());

        constexpr std::size_t frame_count = 12U;
        const std::array<std::uint16_t, frame_count> inputs{0x0000U, 0x0001U, 0x0002U, 0x0004U,
                                                            0x0008U, 0x0010U, 0x0020U, 0x0000U,
                                                            0x0001U, 0x0002U, 0x0000U, 0x0000U};
        for (const auto input : inputs) {
            session->set_input(0, input);
            (void)session->step();
        }

        std::string tessera_version = "0.2.0";
        std::vector<ayther::engine::NativeBackendInfo> backends;
        if (ayther::engine::NativeEmulation::backends(backends).code == 0) {
            for (const auto &backend : backends) {
                if (backend.id == "tessera") {
                    std::string hex;
                    hex.reserve(backend.build_id.size() * 2U);
                    for (const auto byte : backend.build_id) {
                        char buf[3]{};
                        std::snprintf(buf, sizeof(buf), "%02x", static_cast<unsigned>(byte));
                        hex.append(buf);
                    }
                    tessera_version = std::move(hex);
                    break;
                }
            }
        }

        ayther::AytherRecording rec;
        rec.game_id = "MD004SYNTH";
        rec.name = "md004-tessera-take";
        rec.initial_state = initial_state;
        rec.inputs.assign(inputs.begin(), inputs.end());
        rec.stats.assign(frame_count, {1U, 1U, 0U, 0U, 0U, 0U});
        rec.audio_fm_regs.assign(qa::recording_fm_register_bytes, 0U);
        rec.take_id = 0x4D44303034544553ULL;
        rec.emulator_id = "tessera";
        rec.emulator_version = tessera_version;
        rec.determinism_contract = 1U;

        const auto take_path = out_dir / "md004-tessera.arp";
        require(rec.save(take_path.string()), "tessera_recording_save_failed");

        // Also emit a broken-state take for negative state-rejection testing.
        ayther::AytherRecording broken = rec;
        broken.initial_state.assign(64U, 0xAAU);
        broken.take_id = 0x4D44303034424144ULL;
        require(broken.save((out_dir / "md004-tessera-rejected-state.arp").string()),
                "tessera_broken_recording_save_failed");

        std::printf("tessera_md004_fixture: rom_bytes=%zu state_bytes=%zu frames=%zu\n", rom.size(),
                    initial_state.size(), frame_count);
        return 0;
    } catch (const std::exception &error) {
        std::fprintf(stderr, "tessera_md004_fixture: %s\n", error.what());
        return 1;
    }
}
