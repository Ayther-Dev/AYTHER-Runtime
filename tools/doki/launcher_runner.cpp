#include "launcher_runner.h"

#include "serve_client.h"

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <sstream>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <tlhelp32.h>
#else
#include <cerrno>
#include <fcntl.h>
#include <signal.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

namespace ayther::doki {
namespace {

std::optional<std::size_t> parse_usize(std::string_view text) noexcept {
    if (text.empty()) {
        return std::nullopt;
    }
    std::size_t value = 0;
    for (const char ch : text) {
        if (ch < '0' || ch > '9') {
            return std::nullopt;
        }
        value = value * 10U + static_cast<std::size_t>(ch - '0');
    }
    return value;
}

std::string_view next_ws_token(std::string_view &rest) noexcept {
    while (!rest.empty() && (rest.front() == ' ' || rest.front() == '\t')) {
        rest.remove_prefix(1);
    }
    const auto sp = rest.find_first_of(" \t");
    if (sp == std::string_view::npos) {
        auto tok = rest;
        rest = {};
        return tok;
    }
    auto tok = rest.substr(0, sp);
    rest.remove_prefix(sp);
    return tok;
}

PlaybackKind parse_playback_kind(std::string_view playback, std::string_view outcome) noexcept {
    if (playback == "natural_end") {
        return PlaybackKind::natural_end;
    }
    if (playback == "cancelled" || outcome == "cancelled") {
        return PlaybackKind::cancelled;
    }
    if (playback == "interrupted") {
        return PlaybackKind::interrupted;
    }
    return PlaybackKind::failed;
}

std::optional<TraversalKind> parse_traversal_kind(std::string_view traversal) noexcept {
    if (traversal == "linear") {
        return TraversalKind::linear;
    }
    if (traversal == "inspection") {
        return TraversalKind::inspection;
    }
    if (traversal == "post_end_inspection") {
        return TraversalKind::post_end_inspection;
    }
    return std::nullopt;
}

void process_minos_line(std::string_view line, CheckObserver &observer, RequestOutcome &outcome) {
    if (!line.empty() && line.back() == '\r') {
        line.remove_suffix(1);
    }
    if (line.empty()) {
        return;
    }
    observer.on_report(line);

    if (line.starts_with("minos_status: request_accepted:")) {
        outcome.admitted = true;
        observer.on_phase({RequestPhaseKind::running, 0});
        return;
    }
    if (line.starts_with("minos_replay:")) {
        std::string_view rest = line.substr(13);
        while (!rest.empty()) {
            const auto tok = next_ws_token(rest);
            if (tok.starts_with("position=")) {
                if (const auto pos = parse_usize(tok.substr(9))) {
                    observer.on_phase({RequestPhaseKind::running, *pos});
                }
                break;
            }
        }
        return;
    }
    if (line.starts_with("minos_summary:")) {
        std::string_view rest = line.substr(14);
        while (!rest.empty()) {
            const auto tok = next_ws_token(rest);
            if (tok == "linear_complete=true") {
                outcome.linear_complete = true;
            }
        }
        return;
    }
    if (!line.starts_with("take=")) {
        return;
    }

    const auto pos_marker = line.find(" position=");
    if (pos_marker == std::string_view::npos) {
        return;
    }
    TakeOutcome take;
    take.take = std::string{line.substr(5, pos_marker - 5)};
    std::string_view rest = line.substr(pos_marker + 1);
    std::string_view outcome_val;
    std::string_view playback_val;
    while (!rest.empty()) {
        const auto tok = next_ws_token(rest);
        if (tok.starts_with("position=")) {
            take.position = parse_usize(tok.substr(9)).value_or(0);
        } else if (tok.starts_with("outcome=")) {
            outcome_val = tok.substr(8);
        } else if (tok.starts_with("diagnostic=")) {
            take.playback.diagnostic = std::string{tok.substr(11)};
        } else if (tok.starts_with("playback=")) {
            playback_val = tok.substr(9);
        } else if (tok.starts_with("traversal=")) {
            take.traversal = parse_traversal_kind(tok.substr(10));
        } else if (tok.starts_with("evidence=")) {
            take.evidence.complete = (tok.substr(9) == "complete");
        }
    }
    take.playback.kind = parse_playback_kind(playback_val, outcome_val);
    observer.on_take_outcome(take);
    outcome.per_take.push_back(std::move(take));
}

void process_pipe_chunk(std::string &buffer, std::string_view chunk, CheckObserver &observer,
                        RequestOutcome &outcome) {
    buffer.append(chunk);
    std::size_t start = 0;
    for (;;) {
        const auto nl = buffer.find('\n', start);
        if (nl == std::string::npos) {
            break;
        }
        process_minos_line(std::string_view{buffer}.substr(start, nl - start), observer, outcome);
        start = nl + 1U;
    }
    if (start > 0U) {
        buffer.erase(0, start);
    }
}

#if defined(_WIN32)
std::wstring utf8_to_wide(std::string_view s) {
    if (s.empty()) {
        return {};
    }
    const int needed =
        MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0);
    if (needed <= 0) {
        return std::wstring(s.begin(), s.end());
    }
    std::wstring out(static_cast<std::size_t>(needed), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), out.data(), needed);
    return out;
}

std::wstring quote_win_arg(std::wstring_view arg) {
    if (!arg.empty() && arg.find_first_of(L" \t\n\v\"") == std::wstring_view::npos) {
        return std::wstring(arg);
    }
    std::wstring out;
    out.push_back(L'"');
    for (std::size_t i = 0; i < arg.size(); ++i) {
        std::size_t backslashes = 0;
        while (i < arg.size() && arg[i] == L'\\') {
            ++backslashes;
            ++i;
        }
        if (i == arg.size()) {
            out.append(backslashes * 2U, L'\\');
            break;
        }
        if (arg[i] == L'"') {
            out.append(backslashes * 2U + 1U, L'\\');
            out.push_back(L'"');
        } else {
            out.append(backslashes, L'\\');
            out.push_back(arg[i]);
        }
    }
    out.push_back(L'"');
    return out;
}

bool close_descendant_replay_window(DWORD root_pid) {
    std::vector<DWORD> pids{root_pid};
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap != INVALID_HANDLE_VALUE) {
        PROCESSENTRY32W entry{};
        entry.dwSize = sizeof(entry);
        std::vector<std::pair<DWORD, DWORD>> procs;
        if (Process32FirstW(snap, &entry)) {
            do {
                procs.emplace_back(entry.th32ProcessID, entry.th32ParentProcessID);
            } while (Process32NextW(snap, &entry));
        }
        CloseHandle(snap);
        bool added = true;
        while (added) {
            added = false;
            for (const auto &[pid, ppid] : procs) {
                const bool parent_in = std::find(pids.begin(), pids.end(), ppid) != pids.end();
                const bool self_in = std::find(pids.begin(), pids.end(), pid) != pids.end();
                if (parent_in && !self_in) {
                    pids.push_back(pid);
                    added = true;
                }
            }
        }
    }

    struct SearchCtx {
        const std::vector<DWORD> *pids;
        bool posted{};
    } ctx{&pids, false};

    EnumWindows(
        [](HWND hwnd, LPARAM lparam) -> BOOL {
            auto *c = reinterpret_cast<SearchCtx *>(lparam);
            DWORD pid = 0;
            GetWindowThreadProcessId(hwnd, &pid);
            if (std::find(c->pids->begin(), c->pids->end(), pid) == c->pids->end()) {
                return TRUE;
            }
            wchar_t title[256]{};
            GetWindowTextW(hwnd, title, 256);
            if (std::wstring_view{title} == L"AYTHER Runtime - Minos") {
                PostMessageW(hwnd, WM_CLOSE, 0, 0);
                c->posted = true;
                return FALSE;
            }
            return TRUE;
        },
        reinterpret_cast<LPARAM>(&ctx));
    return ctx.posted;
}
#endif

} // namespace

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

    auto cli_args = request.to_cli_args();
    int exit_code = 1;
    bool cancel_sent = false;
    std::string line_buffer;

#if defined(_WIN32)
    SECURITY_ATTRIBUTES sa{};
    sa.nLength = sizeof(sa);
    sa.bInheritHandle = TRUE;
    HANDLE pipe_read = nullptr;
    HANDLE pipe_write = nullptr;
    if (!CreatePipe(&pipe_read, &pipe_write, &sa, 0)) {
        outcome.issues.push_back({"", "launch_failed", {}});
        observer.on_phase({RequestPhaseKind::closed, 0});
        return outcome;
    }
    SetHandleInformation(pipe_read, HANDLE_FLAG_INHERIT, 0);

    std::wstring cmdline = quote_win_arg(minos_exe.wstring()) + L" check";
    for (const auto &arg : cli_args) {
        cmdline.push_back(L' ');
        cmdline += quote_win_arg(utf8_to_wide(arg));
    }

    STARTUPINFOW si{};
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdOutput = pipe_write;
    si.hStdError = pipe_write;
    si.hStdInput = GetStdHandle(STD_INPUT_HANDLE);

    PROCESS_INFORMATION pi{};
    const BOOL created = CreateProcessW(minos_exe.c_str(), cmdline.data(), nullptr, nullptr, TRUE,
                                        CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi);
    CloseHandle(pipe_write);
    if (!created) {
        CloseHandle(pipe_read);
        outcome.issues.push_back({"", "launch_failed", {}});
        observer.on_phase({RequestPhaseKind::closed, 0});
        return outcome;
    }

    observer.on_phase({RequestPhaseKind::running, 0});
    auto cancel_deadline = std::chrono::steady_clock::time_point::max();
    bool terminated = false;

    for (;;) {
        DWORD avail = 0;
        while (PeekNamedPipe(pipe_read, nullptr, 0, nullptr, &avail, nullptr) && avail > 0) {
            char buf[4096];
            DWORD read_bytes = 0;
            if (!ReadFile(pipe_read, buf, sizeof(buf), &read_bytes, nullptr) || read_bytes == 0) {
                break;
            }
            process_pipe_chunk(line_buffer, std::string_view{buf, read_bytes}, observer, outcome);
        }

        if (cancel.is_cancelled()) {
            if (!cancel_sent) {
                cancel_sent = true;
                observer.on_phase({RequestPhaseKind::closing, 0});
                (void)close_descendant_replay_window(pi.dwProcessId);
                cancel_deadline = std::chrono::steady_clock::now() + std::chrono::seconds{5};
            } else if (!terminated && std::chrono::steady_clock::now() >= cancel_deadline) {
                terminated = true;
                TerminateProcess(pi.hProcess, 1);
            } else {
                (void)close_descendant_replay_window(pi.dwProcessId);
            }
        }

        const DWORD wait_rc = WaitForSingleObject(pi.hProcess, 20);
        if (wait_rc == WAIT_OBJECT_0) {
            break;
        }
    }

    for (;;) {
        DWORD avail = 0;
        if (!PeekNamedPipe(pipe_read, nullptr, 0, nullptr, &avail, nullptr) || avail == 0) {
            break;
        }
        char buf[4096];
        DWORD read_bytes = 0;
        if (!ReadFile(pipe_read, buf, sizeof(buf), &read_bytes, nullptr) || read_bytes == 0) {
            break;
        }
        process_pipe_chunk(line_buffer, std::string_view{buf, read_bytes}, observer, outcome);
    }
    if (!line_buffer.empty()) {
        process_minos_line(line_buffer, observer, outcome);
    }

    DWORD raw_exit = 1;
    if (GetExitCodeProcess(pi.hProcess, &raw_exit)) {
        exit_code = static_cast<int>(raw_exit);
    }
    CloseHandle(pipe_read);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
#else
    int pipe_fds[2]{-1, -1};
    if (pipe(pipe_fds) != 0) {
        outcome.issues.push_back({"", "launch_failed", {}});
        observer.on_phase({RequestPhaseKind::closed, 0});
        return outcome;
    }
    const pid_t pid = fork();
    if (pid < 0) {
        close(pipe_fds[0]);
        close(pipe_fds[1]);
        outcome.issues.push_back({"", "launch_failed", {}});
        observer.on_phase({RequestPhaseKind::closed, 0});
        return outcome;
    }
    if (pid == 0) {
        close(pipe_fds[0]);
        dup2(pipe_fds[1], STDOUT_FILENO);
        dup2(pipe_fds[1], STDERR_FILENO);
        close(pipe_fds[1]);
        std::vector<std::string> argv_storage;
        argv_storage.push_back(minos_exe.string());
        argv_storage.push_back("check");
        for (const auto &a : cli_args) {
            argv_storage.push_back(a);
        }
        std::vector<char *> argv_ptrs;
        argv_ptrs.reserve(argv_storage.size() + 1U);
        for (auto &s : argv_storage) {
            argv_ptrs.push_back(s.data());
        }
        argv_ptrs.push_back(nullptr);
        execv(minos_exe.c_str(), argv_ptrs.data());
        _exit(127);
    }
    close(pipe_fds[1]);
    const int flags = fcntl(pipe_fds[0], F_GETFL, 0);
    fcntl(pipe_fds[0], F_SETFL, flags | O_NONBLOCK);
    observer.on_phase({RequestPhaseKind::running, 0});
    int status = 0;
    for (;;) {
        char buf[4096];
        for (;;) {
            const ssize_t n = read(pipe_fds[0], buf, sizeof(buf));
            if (n > 0) {
                process_pipe_chunk(line_buffer, std::string_view{buf, static_cast<std::size_t>(n)},
                                   observer, outcome);
            } else {
                break;
            }
        }
        if (cancel.is_cancelled() && !cancel_sent) {
            cancel_sent = true;
            observer.on_phase({RequestPhaseKind::closing, 0});
            kill(pid, SIGTERM);
        }
        const pid_t w = waitpid(pid, &status, WNOHANG);
        if (w == pid) {
            break;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds{20});
    }
    char buf[4096];
    for (;;) {
        const ssize_t n = read(pipe_fds[0], buf, sizeof(buf));
        if (n <= 0) {
            break;
        }
        process_pipe_chunk(line_buffer, std::string_view{buf, static_cast<std::size_t>(n)},
                           observer, outcome);
    }
    if (!line_buffer.empty()) {
        process_minos_line(line_buffer, observer, outcome);
    }
    close(pipe_fds[0]);
    if (WIFEXITED(status)) {
        exit_code = WEXITSTATUS(status);
    }
#endif

    if (outcome.per_take.empty() && cancel_sent) {
        const auto takes = request.values("--take");
        for (std::size_t i = 0; i < takes.size(); ++i) {
            TakeOutcome take;
            take.position = i;
            take.take = takes[i];
            take.playback.kind = PlaybackKind::cancelled;
            observer.on_take_outcome(take);
            outcome.per_take.push_back(std::move(take));
        }
    }
    if (!outcome.admitted && (exit_code == 0 || exit_code == 2)) {
        outcome.admitted = true;
    }
    if (!outcome.admitted && !cancel_sent) {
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
