#include "launcher_messages.h"
#include "launcher_model.h"
#include "serve_client.h"

#include <filesystem>
#include <iostream>
#include <string>
#include <vector>

namespace la = ayther::doki;

namespace {

int fail(const std::string &msg) {
    std::cerr << "FAIL: " << msg << "\n";
    return 1;
}

std::vector<la::OptionDescriptor> sample_descriptors() {
    la::OptionDescriptor rom;
    rom.id = "rom";
    rom.flag = "--rom";
    rom.kind = la::OptionKind::path;
    rom.required = true;
    la::OptionDescriptor take;
    take.id = "take";
    take.flag = "--take";
    take.kind = la::OptionKind::path;
    take.repeatable = true;
    take.required_group = "material";
    la::OptionDescriptor out;
    out.id = "output";
    out.flag = "--output";
    out.kind = la::OptionKind::path;
    out.required = true;
    return {rom, take, out};
}

} // namespace

// T-DOKI-7: without Minos binary and with an incompatible contract, Doki shows a localized
// error naming both versions and keeps Start disabled.
int main(int argc, char **argv) {
    if (argc < 2) {
        return fail("usage: doki_serve_error_tests <minos-exe>");
    }
    const std::filesystem::path minos_exe = argv[1];

    // 1. Missing Minos binary
    {
        la::ServeClient missing(std::filesystem::temp_directory_path() /
                                "missing_minos_binary_t_doki_7.exe");
        if (missing.ensure_connected()) {
            return fail("expected missing binary to fail");
        }
        const auto st = missing.state();
        const auto es = la::format_serve_error(la::LauncherLanguage::spanish, st);
        const auto en = la::format_serve_error(la::LauncherLanguage::english, st);
        if (!es || !en || *es == *en || es->find("Minos") == std::string::npos) {
            return fail("T-DOKI-7: missing binary error not localized");
        }
        la::LauncherModel model(sample_descriptors());
        model.set("--rom", "C:/roms/game.md");
        model.add_take("C:/takes/a.ayr");
        model.set("--output", "C:/out");
        (void)model.apply_validation_result(
            1, 1,
            la::PreflightResult{.ok = true, .issues = {}, .effective = {}, .diagnostics = {}});
        model.set_serve_launch_allowed(st.launch_allowed);
        if (model.can_start()) {
            return fail("T-DOKI-7: Start must stay disabled when Minos binary is missing");
        }
    }

    // 2. Incompatible contract version (2.0 vs 1.0..1.0)
    {
        la::ServeClient incompatible(minos_exe, "2.0");
        if (incompatible.ensure_connected()) {
            return fail("expected contract 2.0 to fail");
        }
        const auto st = incompatible.state();
        const auto es = la::format_serve_error(la::LauncherLanguage::spanish, st);
        const auto en = la::format_serve_error(la::LauncherLanguage::english, st);
        if (!es || !en || *es == *en) {
            return fail("T-DOKI-7: contract error not localized");
        }
        if (es->find("2.0") == std::string::npos || es->find("1.0") == std::string::npos ||
            en->find("2.0") == std::string::npos || en->find("1.0") == std::string::npos) {
            return fail("T-DOKI-7: contract error must include both versions");
        }
        la::LauncherModel model(sample_descriptors());
        model.set("--rom", "C:/roms/game.md");
        model.add_take("C:/takes/a.ayr");
        model.set("--output", "C:/out");
        (void)model.apply_validation_result(
            1, 1,
            la::PreflightResult{.ok = true, .issues = {}, .effective = {}, .diagnostics = {}});
        model.set_serve_launch_allowed(st.launch_allowed);
        if (model.can_start()) {
            return fail("T-DOKI-7: Start must stay disabled on contract mismatch");
        }
    }

    return 0;
}
