#include "native_session_config.h"

#include <ayther/engine/native_emulation.hpp>

#include <algorithm>
#include <array>
#include <cstdint>
#include <iostream>
#include <memory>
#include <string_view>
#include <vector>

namespace {

bool require(bool condition, std::string_view message) {
    if (condition)
        return true;
    std::cerr << "sg1000_detection_test FAILED: " << message << '\n';
    return false;
}

bool has_backend(std::string_view id) {
    std::vector<ayther::engine::NativeBackendInfo> list;
    if (ayther::engine::NativeEmulation::backends(list).code != 0)
        return false;
    for (const auto &backend : list) {
        if (backend.id == id)
            return true;
    }
    return false;
}

} // namespace

int main() {
    using ayther::runtime::infer_native_system_override;
    using ayther::runtime::megadrive_session_config;

    if (!require(infer_native_system_override("game.sg") == 4, "lowercase .sg override"))
        return 1;
    if (!require(infer_native_system_override("roms/GAME.SG") == 4, "uppercase .SG override"))
        return 1;
    if (!require(infer_native_system_override("C:\\roms\\game.Sg") == 4, "mixed-case .Sg override"))
        return 1;
    if (!require(infer_native_system_override("game.md") == 0, ".md should not override"))
        return 1;
    if (!require(infer_native_system_override("game.sms") == 0, ".sms should not override"))
        return 1;
    if (!require(infer_native_system_override("sg") == 0,
                 "filename without dot should not override"))
        return 1;
    if (!require(infer_native_system_override("") == 0, "empty path should not override"))
        return 1;

    // 32 KiB raw SG-1000 ROM bytes without a TMR SEGA header: without an
    // override, Tessera falls back to Mega Drive or rejects; with `.sg` -> 4,
    // Tessera classifies it as SG-1000 (system 4).
    std::vector<std::uint8_t> sg_rom(32768, 0x00);
    sg_rom[0] = 0xF3; // Z80 DI
    sg_rom[1] = 0xC3; // Z80 JP 0x0000

    const auto without_override = megadrive_session_config(sg_rom, {}, 0);
    if (!require(!without_override.ok || without_override.config.backend_id != "sg1000",
                 "raw ROM without override must not select sg1000")) {
        return 1;
    }

    const auto system_override = infer_native_system_override("homebrew.sg");
    const auto with_override = megadrive_session_config(sg_rom, {}, system_override);
    if (has_backend("sg1000")) {
        if (!require(with_override.ok, "sg1000 config should succeed when backend is present"))
            return 1;
        if (!require(with_override.config.backend_id == "sg1000", "expected backend_id == sg1000"))
            return 1;
        if (!require(with_override.config.system_override == 4, "expected system_override == 4"))
            return 1;

        std::unique_ptr<ayther::engine::NativeEmulation> emulation;
        const auto created =
            ayther::engine::NativeEmulation::create(with_override.config, emulation);
        if (!require(created.code == 0 && emulation != nullptr,
                     "NativeEmulation::create for sg1000 failed")) {
            return 1;
        }
        std::array<ayther::engine::NativeInputAssignment, 24> neutral_input{};
        for (std::uint16_t port = 0; port < 2; ++port) {
            for (std::uint16_t control = 0; control < 12; ++control) {
                neutral_input[static_cast<std::size_t>(port * 12 + control)] = {port, control, 0};
            }
        }

        for (int frame = 0; frame < 5; ++frame) {
            ayther::engine::NativeSessionInfo current{};
            if (!require(emulation->info(current).code == 0,
                         "SG-1000 NativeEmulation::info failed"))
                return 1;
            const auto stepped = emulation->step(
                {current.frame_id.epoch, current.frame_id.frame + 1, neutral_input});
            if (!require(stepped.code == 0, "SG-1000 NativeEmulation::step failed")) {
                std::cerr << "  stepped.code=" << stepped.code << '\n';
                return 1;
            }
        }
        (void)emulation->close();
    } else {
        if (!require(
                !with_override.ok && with_override.reason == "native.unavailable",
                "without sg1000 backend, system 4 detection should fail with native.unavailable")) {
            return 1;
        }
    }

    return 0;
}
