#include "launcher_runner.h"

#include "serve_client.h"

#include <utility>

namespace ayther::doki {

RequestOutcome run_minos_check_process(const DokiRequest &request, CheckObserver &observer,
                                       CancelToken &cancel,
                                       const std::filesystem::path &minos_exe_override) {
    RequestOutcome outcome;
    observer.on_phase({RequestPhaseKind::validating, 0});
    if (cancel.is_cancelled()) {
        outcome.issues.push_back({"", "cancelled", {}});
        observer.on_phase({RequestPhaseKind::closed, 0});
        return outcome;
    }
    const auto minos_exe =
        minos_exe_override.empty() ? discover_minos_executable() : minos_exe_override;
    if (minos_exe.empty()) {
        outcome.issues.push_back({"", "minos_binary_missing", {}});
        observer.on_phase({RequestPhaseKind::closed, 0});
        return outcome;
    }
    ServeClient client(minos_exe);
    if (!client.ensure_connected()) {
        outcome.issues.push_back({"", client.state().error_code, {}});
        observer.on_phase({RequestPhaseKind::closed, 0});
        return outcome;
    }
    observer.on_phase({RequestPhaseKind::running, 0});
    const std::string payload =
        "{\"contract\":\"1.0\",\"op\":\"launch\",\"request\":" + request.to_json_object() + "}";
    const auto resp = client.request_json(payload);
    if (!resp) {
        outcome.issues.push_back({"", "serve_unavailable", {}});
        observer.on_phase({RequestPhaseKind::closed, 0});
        return outcome;
    }
    const auto exit_code = resp->get_int("exit_code").value_or(1);
    outcome.admitted = resp->get_bool("started").value_or(false) && exit_code == 0;
    outcome.linear_complete = outcome.admitted;
    if (!outcome.admitted) {
        outcome.issues.push_back({"", "launch_failed", {}});
    }
    observer.on_phase({RequestPhaseKind::closed, 0});
    return outcome;
}

class LauncherRunner::QueueObserver final : public CheckObserver {
  public:
    explicit QueueObserver(LauncherRunner &runner) : runner_(runner) {}
    void on_phase(RequestPhase phase) override { runner_.push(phase); }
    void on_replay_state(const ReplayStateView &state) override { runner_.push(state); }
    void on_take_outcome(const TakeOutcome &outcome) override { runner_.push(outcome); }
    void on_report(std::string_view line) override { runner_.push(std::string{line}); }

  private:
    LauncherRunner &runner_;
};

LauncherRunner::LauncherRunner(RunFunction run) : run_(std::move(run)) {}

LauncherRunner::~LauncherRunner() {
    cancel();
    if (worker_.joinable())
        worker_.join();
}

bool LauncherRunner::start(DokiRequest request) {
    bool expected = false;
    if (!active_.compare_exchange_strong(expected, true))
        return false;
    if (worker_.joinable())
        worker_.join();
    cancel_ = std::make_unique<CancelToken>();
    worker_ = std::thread{[this, request = std::move(request), token = cancel_.get()] {
        QueueObserver observer{*this};
        RequestOutcome outcome;
        try {
            outcome = run_(request, observer, *token);
        } catch (...) {
            outcome.issues.push_back({"", "launcher_run_failed", {}});
        }
        push(std::move(outcome));
        active_.store(false);
    }};
    return true;
}

void LauncherRunner::cancel() noexcept {
    if (active_.load() && cancel_)
        cancel_->request_cancel();
}

void LauncherRunner::push(RunnerEvent event) {
    const std::lock_guard lock{mutex_};
    events_.push_back(std::move(event));
}

std::vector<RunnerEvent> LauncherRunner::drain() {
    const std::lock_guard lock{mutex_};
    return std::exchange(events_, {});
}

} // namespace ayther::doki
