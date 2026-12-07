#pragma once

#include "doki_types.h"
#include "launcher_model.h"

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <functional>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <vector>

namespace ayther::doki {

using ValidateRpcFn = std::function<PreflightResult(std::string_view level, std::uint64_t token,
                                                    const DokiRequest &request)>;

// Spec 012 (A-13, RF-2.3, RF-2.6, RNF-2): asynchronous validation controller with monotonic
// tokens, 250 ms form budget, background material validation, and "validation unavailable" state.
class ValidationController final {
  public:
    explicit ValidationController(ValidateRpcFn rpc,
                                  std::chrono::milliseconds form_budget = std::chrono::milliseconds{
                                      250});
    ~ValidationController();

    ValidationController(const ValidationController &) = delete;
    ValidationController &operator=(const ValidationController &) = delete;

    // Non-blocking: starts a new validation cycle (form first, then materials in background).
    std::uint64_t begin_validation(const DokiRequest &request);

    // Drains completed responses from the worker thread, discards stale tokens, and checks the
    // 250 ms form budget. Never blocks the UI thread.
    void poll(LauncherModel &model);

    // Synchronous convenience for tests/CLI parity: runs begin_validation and waits up to
    // `form_budget` for the form response.
    void validate_with_budget(LauncherModel &model, const DokiRequest &request);

    [[nodiscard]] std::uint64_t current_token() const noexcept;
    [[nodiscard]] bool form_pending() const noexcept;
    [[nodiscard]] bool materials_pending() const noexcept;

  private:
    struct PendingJob {
        std::uint64_t token{};
        std::string level;
        DokiRequest request;
    };

    struct CompletedJob {
        std::uint64_t token{};
        std::string level;
        PreflightResult result;
    };

    void worker_loop();

    ValidateRpcFn rpc_;
    std::chrono::milliseconds form_budget_;

    mutable std::mutex mutex_;
    std::condition_variable cv_;
    bool stop_{false};
    std::uint64_t next_token_{0};
    std::uint64_t current_token_{0};
    bool form_pending_{false};
    bool materials_pending_{false};
    std::chrono::steady_clock::time_point form_started_at_{};
    DokiRequest latest_request_;
    std::optional<PendingJob> queued_job_;
    std::vector<CompletedJob> completed_;
    std::thread worker_;
};

} // namespace ayther::doki
