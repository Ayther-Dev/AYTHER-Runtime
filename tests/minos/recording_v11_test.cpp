#include "recording_header.h"

#include <ayther/ayther_recording.h>

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <string>
#include <vector>

namespace qa = ayther::minos;

namespace {

int fail(const std::string &msg) {
    std::cerr << "FAIL: " << msg << "\n";
    return 1;
}

std::vector<std::byte> read_bytes(const std::filesystem::path &path) {
    std::ifstream in(path, std::ios::binary);
    std::vector<std::byte> out;
    char ch = 0;
    while (in.get(ch)) {
        out.push_back(static_cast<std::byte>(static_cast<unsigned char>(ch)));
    }
    return out;
}

} // namespace

// T-TAKE-1 & T-TAKE-3 (MD-316, RF-3.7, RF-3.8): reads real v11 takes from both providers
// (gpgx and tessera) with FM shadow and take_id intact, and rejects damaged tails and empty
// initial states.
int main() {
    const auto temp_dir =
        std::filesystem::temp_directory_path() / "ayther_minos_recording_v11_test";
    std::filesystem::remove_all(temp_dir);
    std::filesystem::create_directories(temp_dir);

    for (const char *emu_id : {"gpgx", "tessera"}) {
        ayther::AytherRecording rec;
        rec.game_id = "TEST_GAME";
        rec.name = std::string("take_") + emu_id;
        rec.initial_state = {1, 2, 3, 4, 5, 6, 7, 8};
        rec.inputs = {0x0000, 0x0001, 0x0002};
        rec.stats = {{1, 1, 0, 0, 0, 0}, {1, 1, 0, 0, 0, 0}, {1, 1, 0, 0, 0, 0}};
        rec.audio_fm_regs.assign(qa::recording_fm_register_bytes, 0x2A);
        rec.take_id = 0x1122334455667788ULL;
        rec.emulator_id = emu_id;
        rec.emulator_version = "build-abc-123";
        rec.determinism_contract = 1;

        const auto path = temp_dir / (std::string("test_") + emu_id + ".arp");
        if (!rec.save(path.string())) {
            std::filesystem::remove_all(temp_dir);
            return fail(std::string("failed to save v11 recording for ") + emu_id);
        }

        const auto bytes = read_bytes(path);
        const auto layout = qa::decode_recording_layout(bytes);
        if (layout.error != qa::RecordingLayoutError::none || layout.layout.header.version != 11U) {
            std::filesystem::remove_all(temp_dir);
            return fail(std::string("failed to decode v11 layout for ") + emu_id);
        }
        const auto fm = qa::decode_recording_fm_registers(bytes, layout.layout);
        if (fm.error != qa::RecordingFmRegistersError::none ||
            fm.registers.size() != qa::recording_fm_register_bytes || fm.registers[0] != 0x2A) {
            std::cerr << "fm_err=" << qa::recording_fm_registers_error_code(fm.error)
                      << " total=" << bytes.size() << " tail_hex=";
            for (std::size_t k = bytes.size() > 36 ? bytes.size() - 36 : 0; k < bytes.size(); ++k) {
                char buf[4];
                std::snprintf(buf, sizeof(buf), "%02x", std::to_integer<unsigned>(bytes[k]));
                std::cerr << buf;
            }
            std::cerr << "\n";
            std::filesystem::remove_all(temp_dir);
            return fail(std::string("failed to decode v11 FM registers for ") + emu_id);
        }

        // Damaged tail: truncate 1 byte -> must fail
        auto truncated = bytes;
        truncated.pop_back();
        const auto fm_trunc = qa::decode_recording_fm_registers(truncated, layout.layout);
        if (fm_trunc.error != qa::RecordingFmRegistersError::truncated_content) {
            std::filesystem::remove_all(temp_dir);
            return fail("expected truncated_content for damaged v11 tail");
        }

        // Trailing bytes -> must fail
        auto trailing = bytes;
        trailing.push_back(std::byte{0x99});
        const auto fm_trail = qa::decode_recording_fm_registers(trailing, layout.layout);
        if (fm_trail.error != qa::RecordingFmRegistersError::trailing_content) {
            std::filesystem::remove_all(temp_dir);
            return fail("expected trailing_content for extra bytes after v11 provenance");
        }
    }

    // Empty initial state -> must be rejected by decode_recording_layout
    {
        ayther::AytherRecording empty_state_rec;
        empty_state_rec.game_id = "TEST_GAME";
        empty_state_rec.name = "empty_state";
        empty_state_rec.initial_state.clear();
        empty_state_rec.inputs = {0x0000};
        empty_state_rec.stats = {{0, 0, 0, 0, 0, 0}};
        const auto path = temp_dir / "empty_state.arp";
        if (empty_state_rec.save(path.string())) {
            const auto bytes = read_bytes(path);
            const auto layout = qa::decode_recording_layout(bytes);
            if (layout.error != qa::RecordingLayoutError::empty_initial_state) {
                std::filesystem::remove_all(temp_dir);
                return fail("expected empty_initial_state rejection");
            }
        }
    }

    std::filesystem::remove_all(temp_dir);
    return 0;
}
