#include "launcher_model.h"
#include "launcher_view.h"
#include "serve_client.h"
#include "validation_controller.h"

#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <thread>
#include <vector>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

namespace la = ayther::doki;

namespace {

int fail(const std::string &msg) {
    std::cerr << "FAIL: " << msg << "\n";
    return 1;
}

void write_dummy(const std::filesystem::path &path, const std::string &content) {
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    out << content;
}

} // namespace

// T-DOKI-10: during full validation, Doki's process never opens the ROM, core, pack, or state
// files.
int main(int argc, char **argv) {
    if (argc < 2) {
        return fail("usage: doki_open_files_audit_tests <minos-exe>");
    }
    const std::filesystem::path minos_exe = argv[1];

    const auto temp_dir =
        std::filesystem::temp_directory_path() / "ayther_doki_open_files_audit_test";
    std::filesystem::remove_all(temp_dir);
    std::filesystem::create_directories(temp_dir);

    const auto rom = temp_dir / "game.md";
    const auto core = temp_dir / "core.dll";
    const auto pack = temp_dir / "pack.ay";
    const auto take = temp_dir / "take.ayr";
    const auto state = temp_dir / "state.aystate";
    const auto out_dir = temp_dir / "out";
    std::filesystem::create_directories(out_dir);

    write_dummy(rom, "ROM");
    write_dummy(core, "CORE");
    write_dummy(pack, "PACK");
    write_dummy(take, "TAKE");
    write_dummy(state, "STATE");

    la::ServeClient client(minos_exe);
    if (!client.ensure_connected()) {
        std::filesystem::remove_all(temp_dir);
        return fail("failed to connect to minos serve");
    }
    const auto desc = client.request_json("{\"contract\":\"1.0\",\"op\":\"describe\"}");
    if (!desc) {
        std::filesystem::remove_all(temp_dir);
        return fail("failed to fetch describe");
    }
    const auto descriptors = la::parse_describe_options(*desc);

#ifdef _WIN32
    // Hold exclusive locks (dwShareMode = 0) on ROM, core, pack, take, and state.
    // Any attempt by Doki's process to open them would fail or block.
    std::vector<HANDLE> locks;
    for (const auto &p : {rom, core, pack, take, state}) {
        HANDLE h = CreateFileW(p.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING,
                               FILE_ATTRIBUTE_NORMAL, nullptr);
        if (h == INVALID_HANDLE_VALUE) {
            for (HANDLE prev : locks) {
                CloseHandle(prev);
            }
            std::filesystem::remove_all(temp_dir);
            return fail("failed to lock material file: " + p.string());
        }
        locks.push_back(h);
    }
#endif

    la::LauncherModel model(descriptors);
    model.set("--rom", rom.string());
    model.set("--core", core.string());
    model.set("--pack", pack.string());
    model.add_take(take.string());
    model.set("--output", out_dir.string());

    // Drive Doki's view-model and form validation while all material files are exclusively locked.
    (void)la::launcher_sections(model.descriptors());
    (void)la::field_error(model, la::LauncherLanguage::spanish, "--rom");
    (void)la::summary_rows(model, la::LauncherLanguage::spanish);

    la::ValidationController controller(
        [&client](std::string_view level, std::uint64_t token, const la::DokiRequest &req) {
            la::PreflightResult res;
            // Only `form` runs while Doki holds exclusive locks; `materials` is delegated to
            // `minos serve` (the child process).
            if (level == "form") {
                const std::string payload =
                    "{\"contract\":\"1.0\",\"op\":\"validate\",\"level\":\"form\",\"token\":" +
                    std::to_string(token) + ",\"request\":" + req.to_json_object() + "}";
                const auto resp = client.request_json(payload);
                res.ok = resp && resp->get_bool("ok").value_or(false);
            } else {
                res.ok = true;
            }
            return res;
        });

    controller.validate_with_budget(model, model.request());
    if (model.validation_unavailable()) {
#ifdef _WIN32
        for (HANDLE h : locks) {
            CloseHandle(h);
        }
#endif
        std::filesystem::remove_all(temp_dir);
        return fail("T-DOKI-10: form validation failed while material files were locked");
    }

    for (int i = 0; i < 30 && controller.materials_pending(); ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds{10});
        controller.poll(model);
    }

#ifdef _WIN32
    for (HANDLE h : locks) {
        CloseHandle(h);
    }
#endif
    std::filesystem::remove_all(temp_dir);
    return 0;
}
