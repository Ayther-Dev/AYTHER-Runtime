#include "native_session_config.h"
#include "recording_header.h"
#include "state_inspection.h"

#include <ayther/ayther_core_ffi.h>
#include <ayther/ayther_recording.h>
#include <ayther/ayther_session.h>
#include <ayther/engine/audio_observer.hpp>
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

extern "C" bool ayther_test_pack_builder_finish_trusted(AytherPackBuilder *b, const char *out_path,
                                                        const char *registry_path, char *err_buf,
                                                        std::size_t err_cap);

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
        write_be32(rom, vec, 0x00000800U);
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
    // Request Z80 bus and release Z80 reset so 68000 writes to 0xA04000 reach YM2612.
    emit16(0x33FCU); // move.w #$0100, $00A11100.l
    emit16(0x0100U);
    emit32(0x00A11100U);
    emit16(0x33FCU); // move.w #$0100, $00A11200.l
    emit16(0x0100U);
    emit32(0x00A11200U);
    // movea.l #$00A04000, a0  (YM2612 base)
    emit16(0x207CU);
    emit32(0x00A04000U);
    auto ym_write = [&](const std::uint8_t reg, const std::uint8_t val) {
        // move.b #reg, (a0)
        emit16(0x10BCU);
        emit16(reg);
        emit16(0x4E71U); // nop
        emit16(0x4E71U); // nop
        // move.b #val, 1(a0)
        emit16(0x117CU);
        emit16(val);
        emit16(0x0001U);
        emit16(0x4E71U); // nop
        emit16(0x4E71U); // nop
    };
    ym_write(0xB0U, 0x00U);
    ym_write(0xB4U, 0xC0U); // L+R output
    ym_write(0x30U, 0x71U);
    ym_write(0x40U, 0x23U);
    ym_write(0x4CU, 0x00U); // Op4 TL=0
    ym_write(0x50U, 0x1FU);
    ym_write(0x5CU, 0x1FU); // Op4 AR=31
    ym_write(0x80U, 0x0FU);
    ym_write(0x8CU, 0x0FU); // Op4 RR=15
    ym_write(0xA4U, 0x22U);
    ym_write(0xA0U, 0x69U);
    ym_write(0x28U, 0xF0U); // Key-on ch 0
    // Delay ~30000 loops (~2 frames) then key-off ch 0 so the FM event closes cleanly.
    emit16(0x303CU); // move.w #30000, d0
    emit16(0x7530U);
    emit16(0x51C8U); // dbra d0, -2
    emit16(0xFFFEU);
    ym_write(0x28U, 0x00U); // Key-off ch 0
    // loop: move.b $00A10003.l, $00FF0000.l
    emit16(0x13F9U);
    emit32(0x00A10003U);
    emit32(0x00FF0000U);
    // bra.s -12 (back to loop)
    emit16(0x60F4U);

    // 0x0800: rte (well past the 0x0200 entry program)
    write_be16(rom, 0x0800U, 0x4E73U);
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

std::string rom_crc32_game_id(const std::vector<std::uint8_t> &rom) {
    std::uint32_t crc = 0xFFFFFFFFU;
    for (const std::uint8_t byte : rom) {
        crc ^= byte;
        for (int bit = 0; bit < 8; ++bit) {
            crc = (crc & 1U) != 0U ? (crc >> 1U) ^ 0xEDB88320U : (crc >> 1U);
        }
    }
    crc ^= 0xFFFFFFFFU;
    char buf[20]{};
    std::snprintf(buf, sizeof(buf), "crc32:%08x", static_cast<unsigned>(crc));
    return std::string{buf};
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
        require(prepared.ok, "megadrive_session_config_failed: " + prepared.reason + " (" +
                                 prepared.message + ")");

        std::string observed_signature;
        const auto on_fact = [](void *ctx,
                                const ayther::engine::audio_observation::FactView &fact) noexcept {
            auto *sig = static_cast<std::string *>(ctx);
            if (!sig->empty()) {
                return;
            }
            for (const auto &field : fact.fields) {
                if (field.name == "signature") {
                    if (const auto *val = std::get_if<std::uint64_t>(&field.value)) {
                        if (*val != 0) {
                            char buf[24]{};
                            std::snprintf(buf, sizeof(buf), "0x%016llx",
                                          static_cast<unsigned long long>(*val));
                            *sig = buf;
                            return;
                        }
                    } else if (const auto *sv = std::get_if<std::string_view>(&field.value)) {
                        if (!sv->empty()) {
                            if (sv->starts_with("0x") || sv->starts_with("0X")) {
                                *sig = std::string{*sv};
                            } else {
                                *sig = "0x" + std::string{*sv};
                            }
                            return;
                        }
                    }
                }
            }
        };

        ayther::AytherSession::Config cfg;
        cfg.provider = ayther::EmulationProvider::tessera_native;
        cfg.native_config = std::move(prepared.config);
        cfg.enable_audio = true;
        cfg.audio_observer.context = &observed_signature;
        cfg.audio_observer.on_fact = on_fact;

        auto created = ayther::AytherSession::create(cfg);
        require(static_cast<bool>(created) && created.value.has_value() &&
                    *created.value != nullptr,
                "tessera_session_create_failed");
        auto session = std::move(*created.value);

        std::vector<std::uint8_t> initial_state;
        require(static_cast<bool>(session->serialize(initial_state)),
                "tessera_serialize_initial_state_failed");
        require(!initial_state.empty(), "tessera_initial_state_empty");
        const auto state_insp = qa::inspect_state_bytes(std::as_bytes(std::span{initial_state}));
        require(state_insp.error == qa::StateInspectionError::none &&
                    state_insp.kind == qa::StateFamilyKind::tessera_checkpoint &&
                    state_insp.family == "tessera" && state_insp.tessera.has_value() &&
                    state_insp.tessera->trace_length == 0U,
                "tessera_initial_state_inspection_failed");
        write_file(out_dir / "md004-tessera.state", initial_state.data(), initial_state.size());

        // Also wrap the real TSCHK001 checkpoint in AYTHSTAT v2 ("tessera") for T-STATE-1.
        std::vector<std::uint8_t> wrapped_v2;
        const std::string_view magic = "AYTHSTAT";
        const std::string_view emu_id = "tessera";
        wrapped_v2.insert(wrapped_v2.end(), magic.begin(), magic.end());
        auto push_le = [&](auto val) {
            for (std::size_t i = 0; i < sizeof(val); ++i) {
                wrapped_v2.push_back(static_cast<std::uint8_t>(val & 0xffU));
                val >>= 8U;
            }
        };
        push_le(std::uint32_t{2U});
        push_le(static_cast<std::uint16_t>(emu_id.size()));
        wrapped_v2.insert(wrapped_v2.end(), emu_id.begin(), emu_id.end());
        push_le(std::uint32_t{1U});
        push_le(static_cast<std::uint64_t>(initial_state.size()));
        std::uint32_t fnv = 2166136261U;
        for (const std::uint8_t b : initial_state) {
            fnv ^= b;
            fnv *= 16777619U;
        }
        push_le(fnv);
        wrapped_v2.insert(wrapped_v2.end(), initial_state.begin(), initial_state.end());
        write_file(out_dir / "md004-tessera-aythstat-v2.state", wrapped_v2.data(),
                   wrapped_v2.size());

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

        const std::string game_id = rom_crc32_game_id(rom);

        ayther::AytherRecording rec;
        rec.game_id = game_id;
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

        // Emit T-TAKE-2 negative takes: gpgx provenance and damaged TSCHK001 initial state.
        {
            ayther::AytherRecording gpgx_rec = rec;
            gpgx_rec.emulator_id = "gpgx";
            gpgx_rec.emulator_version = "1.7.4";
            require(gpgx_rec.save((out_dir / "md004-gpgx-provenance.arp").string()),
                    "gpgx_provenance_save_failed");

            ayther::AytherRecording bad_chk_rec = rec;
            bad_chk_rec.initial_state[24U] ^= 0x01U;
            require(bad_chk_rec.save((out_dir / "md004-tessera-corrupt-state.arp").string()),
                    "corrupt_state_take_save_failed");
        }

        // Emit a reference v9 take (no take_id/provenance) with the same initial state & FM shadow
        // for T-FM-1 anchor-sequence comparison (MD-315).
        {
            std::ifstream v11_in(take_path, std::ios::binary);
            require(static_cast<bool>(v11_in), "open_v11_take_failed");
            std::vector<std::uint8_t> v9_bytes{std::istreambuf_iterator<char>{v11_in},
                                               std::istreambuf_iterator<char>{}};
            require(v9_bytes.size() >= 20U, "v11_take_too_small");
            const std::size_t n = v9_bytes.size();
            const std::uint32_t trailing_size =
                static_cast<std::uint32_t>(v9_bytes[n - 4U]) |
                (static_cast<std::uint32_t>(v9_bytes[n - 3U]) << 8U) |
                (static_cast<std::uint32_t>(v9_bytes[n - 2U]) << 16U) |
                (static_cast<std::uint32_t>(v9_bytes[n - 1U]) << 24U);
            const std::size_t trim = 8U + static_cast<std::size_t>(trailing_size) + 4U;
            require(n > trim + 16U, "v11_trim_invalid");
            v9_bytes.resize(n - trim);
            v9_bytes[4U] = 9U;
            v9_bytes[5U] = 0U;
            v9_bytes[6U] = 0U;
            v9_bytes[7U] = 0U;

            std::vector<std::byte> check_bytes(v9_bytes.size());
            std::memcpy(check_bytes.data(), v9_bytes.data(), v9_bytes.size());
            const auto v9_layout = qa::decode_recording_layout(check_bytes);
            require(v9_layout.error == qa::RecordingLayoutError::none &&
                        v9_layout.layout.header.version == 9U,
                    "v9_take_decode_failed");
            const auto v9_fm = qa::decode_recording_fm_registers(check_bytes, v9_layout.layout);
            require(v9_fm.error == qa::RecordingFmRegistersError::none &&
                        v9_fm.registers.size() == qa::recording_fm_register_bytes,
                    "v9_fm_decode_failed");
            write_file(out_dir / "md004-ref-v9.arp", v9_bytes.data(), v9_bytes.size());
        }

        // Also emit a broken-state take for negative state-rejection testing.
        ayther::AytherRecording broken = rec;
        broken.initial_state.assign(64U, 0xAAU);
        broken.take_id = 0x4D44303034424144ULL;
        require(broken.save((out_dir / "md004-tessera-rejected-state.arp").string()),
                "tessera_broken_recording_save_failed");

        // Emit a signed HD pack + trust registry for Tessera pack integration tests (MD-313).
        constexpr std::array<std::uint8_t, 60> known_wav{
            'R', 'I', 'F', 'F', 52, 0, 0,   0,   'W', 'A',  'V',  'E', 'f', 'm',  't',
            ' ', 16,  0,   0,   0,  1, 0,   2,   0,   0x44, 0xAC, 0,   0,   0x10, 0xB1,
            2,   0,   4,   0,   16, 0, 'd', 'a', 't', 'a',  16,   0,   0,   0,    1,
            0,   1,   0,   2,   0,  2, 0,   3,   0,   3,    0,    4,   0,   4,    0};
        std::array<char, 33> asset_id{};
        require(ayther_asset_id_bytes(known_wav.data(), known_wav.size(), asset_id.data(),
                                      asset_id.size()),
                "asset_id_bytes_failed");

        const std::string manifest_toml = "[pack]\n"
                                          "name = \"AYTHER MD004 Synthetic HD\"\n"
                                          "version = \"1.0.0\"\n"
                                          "game_id = \"" +
                                          game_id +
                                          "\"\n"
                                          "author = \"AYTHER QA\"\n"
                                          "description = \"MD-004 synthetic QA pack\"\n"
                                          "license = \"MIT\"\n"
                                          "ayther_min = \"0.1.0\"\n"
                                          "[regions]\n"
                                          "default = \"NTSC\"\n"
                                          "supported = [\"NTSC\"]\n";
        const std::string credits_toml = "[[author]]\n"
                                         "name = \"AYTHER QA\"\n"
                                         "role = \"synthetic-test\"\n";
        if (observed_signature.empty()) {
            // Fallback: compute the deterministic signature of the YM2612 key-on/key-off sequence.
            AytherAudioEventDetector *det = ayther_audio_event_new();
            require(det != nullptr, "detector_new_failed");
            const std::array<AytherAudioWrite, 3> key_on{
                {{100, 0x00A0, 0x69, 0}, {120, 0x00A4, 0x22, 0}, {140, 0x0028, 0xF0, 0}}};
            const std::array<AytherAudioWrite, 1> key_off{{{100, 0x0028, 0x00, 0}}};
            ayther_audio_event_process_frame(det, 1, key_on.data(),
                                             static_cast<std::uint32_t>(key_on.size()));
            ayther_audio_event_process_frame(det, 2, key_off.data(),
                                             static_cast<std::uint32_t>(key_off.size()));
            AytherAudioEvent ev{};
            if (ayther_audio_event_get(det, &ev, 1) == 1 && ev.signature != 0) {
                char buf[24]{};
                std::snprintf(buf, sizeof(buf), "0x%016llx",
                              static_cast<unsigned long long>(ev.signature));
                observed_signature = buf;
            }
            ayther_audio_event_free(det);
        }
        require(!observed_signature.empty(), "md004_observed_signature_empty");
        const std::string audio_events_toml = "[[event]]\n"
                                              "signature = \"" +
                                              observed_signature +
                                              "\"\n"
                                              "asset = \"" +
                                              std::string{asset_id.data()} +
                                              "\"\n"
                                              "looping = false\n";
        const std::string asset_path = "assets/" + std::string{asset_id.data()};

        AytherPackBuilder *builder = ayther_pack_builder_new();
        require(builder != nullptr, "pack_builder_new_failed");
        require(ayther_pack_builder_add_bytes(
                    builder, "manifest.toml",
                    reinterpret_cast<const std::uint8_t *>(manifest_toml.data()),
                    manifest_toml.size()),
                "pack_add_manifest_failed");
        require(ayther_pack_builder_add_bytes(
                    builder, "credits.toml",
                    reinterpret_cast<const std::uint8_t *>(credits_toml.data()),
                    credits_toml.size()),
                "pack_add_credits_failed");
        require(ayther_pack_builder_add_bytes(
                    builder, "audio_events.toml",
                    reinterpret_cast<const std::uint8_t *>(audio_events_toml.data()),
                    audio_events_toml.size()),
                "pack_add_audio_events_failed");
        require(ayther_pack_builder_add_bytes(builder, asset_path.c_str(), known_wav.data(),
                                              known_wav.size()),
                "pack_add_asset_failed");
        const auto pack_path = out_dir / "md004-tessera.ay";
        const auto trust_path = out_dir / "md004-tessera-trust.toml";
        std::array<char, 512> err_buf{};
        require(ayther_test_pack_builder_finish_trusted(builder, pack_path.string().c_str(),
                                                        trust_path.string().c_str(), err_buf.data(),
                                                        err_buf.size()),
                std::string{"pack_builder_finish_trusted_failed: "} + err_buf.data());
        ayther_pack_builder_free(builder);

        AyArchive *trusted =
            ayther_pack_open_trusted(pack_path.string().c_str(), trust_path.string().c_str());
        require(trusted != nullptr, "md004_pack_open_trusted_failed");
        ayther_pack_close(trusted);

        // Emit pad timelines (power_on and state) for Tessera timeline integration (MD-313).
        const std::string timeline_poweron = "start power_on\npress b 4f\nwait 4f\n";
        write_file(out_dir / "md004-timeline-poweron.toml", timeline_poweron.data(),
                   timeline_poweron.size());

        const auto state_str = (out_dir / "md004-tessera.state").generic_string();
        const std::string timeline_state = "start state " + state_str + "\npress a 4f\nwait 4f\n";
        write_file(out_dir / "md004-timeline-state.toml", timeline_state.data(),
                   timeline_state.size());

        const auto wrapped_str = (out_dir / "md004-tessera-aythstat-v2.state").generic_string();
        const std::string timeline_wrapped =
            "timeline 2.0\nstart state tessera \"" + wrapped_str + "\"\nwait 4f\n";
        write_file(out_dir / "md004-timeline-state-wrapped.toml", timeline_wrapped.data(),
                   timeline_wrapped.size());

        // Emit a bookmark with its 512-byte .fm sidecar for T-FM-1 (MD-315).
        const auto seeded_state_path = out_dir / "md004-tessera-seeded.state";
        write_file(seeded_state_path, initial_state.data(), initial_state.size());
        write_file(out_dir / "md004-tessera-seeded.fm", rec.audio_fm_regs.data(),
                   rec.audio_fm_regs.size());
        const std::string timeline_fm =
            "start state " + seeded_state_path.generic_string() + "\nwait 12f\n";
        write_file(out_dir / "md004-timeline-fm.toml", timeline_fm.data(), timeline_fm.size());

        std::printf("tessera_md004_fixture: rom_bytes=%zu state_bytes=%zu frames=%zu sig=%s\n",
                    rom.size(), initial_state.size(), frame_count, observed_signature.c_str());
        return 0;
    } catch (const std::exception &error) {
        std::fprintf(stderr, "tessera_md004_fixture: %s\n", error.what());
        return 1;
    }
}
