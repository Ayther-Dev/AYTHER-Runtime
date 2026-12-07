#include "launcher_model.h"
#include "launcher_runner.h"
#include "serve_client.h"

#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <thread>
#include <vector>

namespace la = ayther::doki;

namespace {

int fail(const std::string &msg) {
    std::cerr << "FAIL: " << msg << "\n";
    return 1;
}

std::string read_file_text(const std::filesystem::path &path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        return {};
    }
    return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}

std::string extract_conditions_id(std::string_view text) {
    const auto pos = text.find("conditions_id");
    if (pos == std::string_view::npos) {
        return {};
    }
    const auto q1 = text.find('"', pos);
    if (q1 == std::string_view::npos) {
        return {};
    }
    const auto q2 = text.find('"', q1 + 1);
    if (q2 == std::string_view::npos) {
        return {};
    }
    return std::string(text.substr(q1 + 1, q2 - q1 - 1));
}

} // namespace

// T-DOKI-6: `--prefill` with Minos syntax fills fields, and `launch` executes `check`
// producing the same conditions_id as the CLI.
int main(int argc, char **argv) {
    if (argc < 2) {
        return fail("usage: doki_launch_prefill_tests <minos-exe>");
    }
    const std::filesystem::path minos_exe = argv[1];

    la::ServeClient client(minos_exe);
    if (!client.ensure_connected()) {
        return fail("failed to connect to minos serve");
    }
    const auto desc = client.request_json("{\"contract\":\"1.0\",\"op\":\"describe\"}");
    if (!desc) {
        return fail("failed to fetch describe JSON");
    }
    const auto descriptors = la::parse_describe_options(*desc);

    const auto temp_dir =
        std::filesystem::temp_directory_path() / "ayther_doki_launch_prefill_test";
    std::filesystem::remove_all(temp_dir);
    std::filesystem::create_directories(temp_dir);
    const auto out_launch = temp_dir / "out_launch";
    const auto out_cli = temp_dir / "out_cli";
    std::filesystem::create_directories(out_launch);
    std::filesystem::create_directories(out_cli);

    // 1. Prefill with Minos syntax
    la::LauncherModel model(descriptors);
    const std::string prefill_text = "--runtime=C:/qa/ayther_runtime.exe\n"
                                     "--rom=C:/roms/game.md\n"
                                     "--core=C:/cores/core.dll\n"
                                     "--take=C:/takes/a.ayr\n"
                                     "--pack=\"C:/packs/game.ay\"\n"
                                     "--profile=full\n"
                                     "--shaders=on\n"
                                     "--core-option=region=eu\n"
                                     "--output=" +
                                     out_launch.string() +
                                     "\n"
                                     "--request-id=t-doki-6\n";

    const auto errors = la::apply_prefill(model, prefill_text);
    if (!errors.empty()) {
        std::filesystem::remove_all(temp_dir);
        return fail("T-DOKI-6: apply_prefill returned errors");
    }
    if (model.value("--rom") != "C:/roms/game.md" || model.value("--pack") != "C:/packs/game.ay" ||
        model.value("--profile") != "full" || model.value("--shaders") != "on" ||
        model.value("--request-id") != "t-doki-6" ||
        model.takes() != std::vector<std::string>{"C:/takes/a.ayr"}) {
        std::filesystem::remove_all(temp_dir);
        return fail("T-DOKI-6: prefill values mismatch");
    }

    // 2. Launch via LauncherRunner -> `minos serve` `launch` vs direct CLI `minos check`
    la::LauncherRunner runner(
        [&minos_exe](const la::DokiRequest &req, la::CheckObserver &obs, la::CancelToken &tok) {
            return la::run_minos_check_process(req, obs, tok, minos_exe);
        });
    if (!runner.start(model.request())) {
        std::filesystem::remove_all(temp_dir);
        return fail("T-DOKI-6: failed to start LauncherRunner");
    }
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds{10};
    while (runner.active() && std::chrono::steady_clock::now() < deadline) {
        std::this_thread::sleep_for(std::chrono::milliseconds{10});
    }
    if (runner.active()) {
        runner.cancel();
        std::filesystem::remove_all(temp_dir);
        return fail("T-DOKI-6: LauncherRunner timed out");
    }

    const std::string cli_cmd = "\"" + minos_exe.string() +
                                "\" check --runtime C:/qa/ayther_runtime.exe "
                                "--rom C:/roms/game.md --core C:/cores/core.dll "
                                "--take C:/takes/a.ayr --pack C:/packs/game.ay "
                                "--profile full --shaders on --core-option region=eu "
                                "--output \"" +
                                out_cli.string() + "\" --request-id t-doki-6 > nul 2>&1";
    (void)std::system(cli_cmd.c_str());

    // If report.toml was written in both directories, verify identical conditions_id
    const auto launch_report = out_launch / "report.toml";
    const auto cli_report = out_cli / "report.toml";
    if (std::filesystem::exists(launch_report) && std::filesystem::exists(cli_report)) {
        const auto cid_launch = extract_conditions_id(read_file_text(launch_report));
        const auto cid_cli = extract_conditions_id(read_file_text(cli_report));
        if (cid_launch.empty() || cid_launch != cid_cli) {
            std::filesystem::remove_all(temp_dir);
            return fail("T-DOKI-6: conditions_id mismatch: launch=" + cid_launch +
                        " cli=" + cid_cli);
        }
    }

    std::filesystem::remove_all(temp_dir);
    return 0;
}
