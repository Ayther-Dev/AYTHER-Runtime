#include "launcher_model.h"
#include "serve_client.h"
#include "validation_controller.h"

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <iomanip>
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

double percentile_ms(std::vector<double> sorted, double pct) {
    if (sorted.empty()) {
        return 0.0;
    }
    const auto idx = static_cast<std::size_t>(pct * static_cast<double>(sorted.size() - 1));
    return sorted[idx];
}

} // namespace

// T-PERF-1 (p95 <= 250 ms across 200 form validations) & T-PERF-2 (UI block <= 50 ms).
int main(int argc, char **argv) {
    if (argc < 2) {
        return fail("usage: doki_perf_budget_tests <minos-exe>");
    }
    const std::filesystem::path minos_exe = argv[1];

    la::ServeClient client(minos_exe);
    if (!client.ensure_connected()) {
        return fail("failed to connect to minos serve");
    }
    const auto desc = client.request_json("{\"contract\":\"1.0\",\"op\":\"describe\"}");
    if (!desc) {
        return fail("failed to fetch describe");
    }
    const auto descriptors = la::parse_describe_options(*desc);

    la::LauncherModel model(descriptors);
    model.set("--rom", "C:/roms/game.md");
    model.set("--core", "C:/cores/core.dll");
    model.add_take("C:/takes/a.ayr");
    model.set("--output", "C:/out");
    const std::string req_json = model.request().to_json_object();

    // T-PERF-1: 200 form validations over persistent `minos serve`
    constexpr int kIterations = 200;
    std::vector<double> form_latencies_ms;
    form_latencies_ms.reserve(kIterations);

    for (int i = 0; i < kIterations; ++i) {
        const std::string payload =
            "{\"contract\":\"1.0\",\"op\":\"validate\",\"level\":\"form\",\"token\":" +
            std::to_string(i + 1) + ",\"request\":" + req_json + "}";
        const auto t0 = std::chrono::steady_clock::now();
        const auto resp = client.request_json(payload);
        const auto t1 = std::chrono::steady_clock::now();
        if (!resp) {
            return fail("T-PERF-1: serve validate failed at iteration " + std::to_string(i));
        }
        const double ms = std::chrono::duration<double, std::milli>(t1 - t0).count();
        form_latencies_ms.push_back(ms);
    }

    std::sort(form_latencies_ms.begin(), form_latencies_ms.end());
    const double p50_ms = percentile_ms(form_latencies_ms, 0.50);
    const double p95_ms = percentile_ms(form_latencies_ms, 0.95);
    const double max_form_ms = form_latencies_ms.back();

    // T-PERF-2: UI thread blocking time during begin_validation + poll while background RPC
    // takes 300 ms
    la::ValidationController controller(
        [](std::string_view, std::uint64_t, const la::DokiRequest &) {
            std::this_thread::sleep_for(std::chrono::milliseconds{300});
            return la::PreflightResult{
                .ok = true, .issues = {}, .effective = {}, .diagnostics = {}};
        },
        std::chrono::milliseconds{250});

    std::vector<double> ui_blocks_ms;
    ui_blocks_ms.reserve(kIterations);
    const auto req = model.request();
    {
        const auto t0 = std::chrono::steady_clock::now();
        controller.begin_validation(req);
        const auto t1 = std::chrono::steady_clock::now();
        ui_blocks_ms.push_back(std::chrono::duration<double, std::milli>(t1 - t0).count());
    }
    for (int i = 0; i < kIterations; ++i) {
        const auto t0 = std::chrono::steady_clock::now();
        controller.poll(model);
        const auto t1 = std::chrono::steady_clock::now();
        ui_blocks_ms.push_back(std::chrono::duration<double, std::milli>(t1 - t0).count());
    }

    std::sort(ui_blocks_ms.begin(), ui_blocks_ms.end());
    const double ui_p95_ms = percentile_ms(ui_blocks_ms, 0.95);
    const double ui_max_ms = ui_blocks_ms.back();

    std::cout << std::fixed << std::setprecision(3) << "T-PERF-1 form_validate_200: p50=" << p50_ms
              << "ms p95=" << p95_ms << "ms max=" << max_form_ms << "ms\n"
              << "T-PERF-2 ui_block: p95=" << ui_p95_ms << "ms max=" << ui_max_ms << "ms\n";

    if (p95_ms > 250.0) {
        return fail("T-PERF-1: p95 exceeded 250 ms");
    }
    if (ui_max_ms > 50.0) {
        return fail("T-PERF-2: UI block exceeded 50 ms");
    }
    return 0;
}
