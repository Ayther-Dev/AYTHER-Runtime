#include "check_execution.h"
#include "effective_values.h"

#include <algorithm>
#include <iostream>
#include <string>
#include <vector>

namespace qa = ayther::minos;

namespace {

int fail(const std::string &msg) {
    std::cerr << "FAIL: " << msg << "\n";
    return 1;
}

bool contains(const std::vector<std::wstring> &args, const std::wstring &needle) {
    return std::find(args.begin(), args.end(), needle) != args.end();
}

} // namespace

// MD-302: `--qa-session` receives `--provider tessera` and omits `--core`, while `libretro`
// retains `--core`.
int main() {
    qa::EffectiveRequest tessera_req;
    tessera_req.provider = "tessera";
    tessera_req.rom = "C:/roms/md-004.md";

    const auto tessera_args =
        qa::runtime_replay_arguments(tessera_req, "ctrl", "data", "run-1", 0, true);
    if (!contains(tessera_args, L"--qa-session") || !contains(tessera_args, L"--provider") ||
        !contains(tessera_args, L"tessera")) {
        return fail("expected --qa-session and --provider tessera");
    }
    if (contains(tessera_args, L"--core")) {
        return fail("tessera --qa-session arguments must omit --core");
    }

    qa::EffectiveRequest libretro_req;
    libretro_req.provider = "libretro";
    libretro_req.core = "C:/cores/gpgx.dll";
    libretro_req.rom = "C:/roms/game.md";

    const auto libretro_args =
        qa::runtime_replay_arguments(libretro_req, "ctrl", "data", "run-2", 0, true);
    if (!contains(libretro_args, L"--provider") || !contains(libretro_args, L"libretro") ||
        !contains(libretro_args, L"--core")) {
        return fail("libretro --qa-session arguments must include --provider libretro and --core");
    }

    return 0;
}
