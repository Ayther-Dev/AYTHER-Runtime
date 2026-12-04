#include "validation_controller.h"

#include <utility>

namespace ayther::doki {

ValidationController::ValidationController(ValidateRpcFn rpc, std::chrono::milliseconds form_budget)
    : rpc_(std::move(rpc)), form_budget_(form_budget) {
    worker_ = std::thread(&ValidationController::worker_loop, this);
}

ValidationController::~ValidationController() {
    {
        std::lock_guard lock(mutex_);
        stop_ = true;
    }
    cv_.notify_all();
    if (worker_.joinable()) {
        worker_.join();
    }
}

std::uint64_t ValidationController::begin_validation(const DokiRequest &request) {
    std::uint64_t token = 0;
    {
        std::lock_guard lock(mutex_);
        token = ++next_token_;
        current_token_ = token;
        latest_request_ = request;
        form_pending_ = true;
        materials_pending_ = false;
        form_started_at_ = std::chrono::steady_clock::now();
        queued_job_ = PendingJob{token, "form", request};
    }
    cv_.notify_one();
    return token;
}

void ValidationController::poll(LauncherModel &model) {
    std::vector<CompletedJob> ready;
    std::uint64_t active_token = 0;
    bool timed_out = false;
    std::optional<PendingJob> next_materials;

    {
        std::lock_guard lock(mutex_);
        ready = std::exchange(completed_, {});
        active_token = current_token_;
        if (form_pending_ &&
            (std::chrono::steady_clock::now() - form_started_at_) >= form_budget_) {
            timed_out = true;
        }
    }

    for (auto &job : ready) {
        if (job.token != active_token) {
            continue; // T-DOKI-3: discard stale token response
        }
        const bool applied =
            model.apply_validation_result(job.token, active_token, std::move(job.result));
        if (applied && job.level == "form") {
            std::lock_guard lock(mutex_);
            if (current_token_ == job.token) {
                form_pending_ = false;
                materials_pending_ = true;
                next_materials = PendingJob{job.token, "materials", latest_request_};
                queued_job_ = std::move(next_materials);
                cv_.notify_one();
            }
        } else if (applied && job.level == "materials") {
            std::lock_guard lock(mutex_);
            if (current_token_ == job.token) {
                materials_pending_ = false;
            }
        }
    }

    if (timed_out) {
        std::lock_guard lock(mutex_);
        if (form_pending_ && current_token_ == active_token) {
            model.set_validation_unavailable(true);
        }
    }
}

void ValidationController::validate_with_budget(LauncherModel &model, const DokiRequest &request) {
    const auto token = begin_validation(request);
    const auto deadline = std::chrono::steady_clock::now() + form_budget_;
    while (std::chrono::steady_clock::now() < deadline) {
        poll(model);
        {
            std::lock_guard lock(mutex_);
            if (!form_pending_ || current_token_ != token) {
                return;
            }
        }
        std::this_thread::sleep_for(std::chrono::milliseconds{5});
    }
    poll(model);
}

std::uint64_t ValidationController::current_token() const noexcept {
    std::lock_guard lock(mutex_);
    return current_token_;
}

bool ValidationController::form_pending() const noexcept {
    std::lock_guard lock(mutex_);
    return form_pending_;
}

bool ValidationController::materials_pending() const noexcept {
    std::lock_guard lock(mutex_);
    return materials_pending_;
}

void ValidationController::worker_loop() {
    while (true) {
        PendingJob job;
        {
            std::unique_lock lock(mutex_);
            cv_.wait(lock, [this] { return stop_ || queued_job_.has_value(); });
            if (stop_) {
                return;
            }
            job = std::move(*queued_job_);
            queued_job_.reset();
        }
        PreflightResult res;
        if (rpc_) {
            res = rpc_(job.level, job.token, job.request);
        }
        {
            std::lock_guard lock(mutex_);
            if (job.token == current_token_) {
                completed_.push_back(CompletedJob{job.token, std::move(job.level), std::move(res)});
            }
        }
    }
}

} // namespace ayther::doki
