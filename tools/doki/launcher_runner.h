#pragma once

#include "doki_types.h"

#include <atomic>
#include <filesystem>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <thread>
#include <variant>
#include <vector>

namespace ayther::doki {

class CheckObserver {
  public:
    virtual ~CheckObserver() = default;
    virtual void on_phase(RequestPhase phase) = 0;
    virtual void on_replay_state(const ReplayStateView &state) = 0;
    virtual void on_take_outcome(const TakeOutcome &outcome) = 0;
    virtual void on_report(std::string_view line) = 0;
};

using RunFunction =
    std::function<RequestOutcome(const DokiRequest &, CheckObserver &, CancelToken &)>;

using RunnerEvent =
    std::variant<RequestPhase, ReplayStateView, TakeOutcome, RequestOutcome, std::string>;

[[nodiscard]] RequestOutcome run_minos_check_process(const DokiRequest &request,
                                                     CheckObserver &observer, CancelToken &cancel,
                                                     const std::filesystem::path &minos_exe);
[[nodiscard]] inline RequestOutcome
run_minos_check_process(const DokiRequest &request, CheckObserver &observer, CancelToken &cancel) {
    return run_minos_check_process(request, observer, cancel, {});
}

class LauncherRunner final {
  public:
    explicit LauncherRunner(RunFunction run = [](const DokiRequest &req, CheckObserver &obs,
                                                 CancelToken &tok) {
        return run_minos_check_process(req, obs, tok);
    });
    ~LauncherRunner();
    LauncherRunner(const LauncherRunner &) = delete;
    LauncherRunner &operator=(const LauncherRunner &) = delete;

    // False while a request is active: a second activation never starts another run.
    bool start(DokiRequest request);
    void cancel() noexcept;
    [[nodiscard]] bool active() const noexcept { return active_.load(); }
    [[nodiscard]] std::vector<RunnerEvent> drain();

  private:
    class QueueObserver;

    void push(RunnerEvent event);

    RunFunction run_;
    std::thread worker_;
    std::unique_ptr<CancelToken> cancel_;
    std::atomic<bool> active_{};
    std::mutex mutex_;
    std::vector<RunnerEvent> events_;
};

} // namespace ayther::doki
