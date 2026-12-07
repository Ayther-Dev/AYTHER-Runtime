#include "serve_client.h"

#include <chrono>
#include <cstdlib>
#include <system_error>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#else
#include <csignal>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

namespace ayther::doki {

struct ServeClient::ProcessHandle {
#ifdef _WIN32
    HANDLE process{nullptr};
    HANDLE stdin_write{nullptr};
    HANDLE stdout_read{nullptr};
    std::string read_buffer;
#else
    pid_t pid{-1};
    int stdin_write{-1};
    int stdout_read{-1};
    std::string read_buffer;
#endif
};

namespace {

std::string_view minos_executable_name() noexcept {
#ifdef _WIN32
    return "minos.exe";
#else
    return "minos";
#endif
}

std::optional<BinaryFingerprint> compute_fingerprint(const std::filesystem::path &path) {
    if (path.empty()) {
        return std::nullopt;
    }
    std::error_code ec;
    if (!std::filesystem::is_regular_file(path, ec) || ec) {
        return std::nullopt;
    }
    const auto size = std::filesystem::file_size(path, ec);
    if (ec) {
        return std::nullopt;
    }
    const auto mtime = std::filesystem::last_write_time(path, ec);
    if (ec) {
        return std::nullopt;
    }
    const auto mtime_ns =
        std::chrono::duration_cast<std::chrono::nanoseconds>(mtime.time_since_epoch()).count();
    return BinaryFingerprint{
        .path = std::filesystem::weakly_canonical(path, ec),
        .size = size,
        .mtime_ns = mtime_ns,
    };
}

} // namespace

std::optional<std::string> read_env_var(const char *name) {
#ifdef _WIN32
    char *raw = nullptr;
    std::size_t len = 0;
    if (_dupenv_s(&raw, &len, name) != 0 || raw == nullptr) {
        return std::nullopt;
    }
    std::string value(raw);
    std::free(raw);
    if (value.empty()) {
        return std::nullopt;
    }
    return value;
#else
    if (const char *env = std::getenv(name); env != nullptr && *env != '\0') {
        return std::string(env);
    }
    return std::nullopt;
#endif
}

std::filesystem::path discover_minos_executable(const std::filesystem::path &doki_directory) {
    const std::string_view name = minos_executable_name();
    if (const auto env = read_env_var("AYTHER_MINOS_EXE")) {
        std::error_code ec;
        std::filesystem::path candidate(*env);
        if (std::filesystem::is_regular_file(candidate, ec) && !ec) {
            return candidate;
        }
    }
    if (!doki_directory.empty()) {
        std::error_code ec;
        const auto beside = doki_directory / name;
        if (std::filesystem::is_regular_file(beside, ec) && !ec) {
            return beside;
        }
    }
    std::error_code ec;
    const auto cwd_candidate = std::filesystem::current_path(ec) / name;
    if (!ec && std::filesystem::is_regular_file(cwd_candidate, ec) && !ec) {
        return cwd_candidate;
    }
    return {};
}

ServeClient::ServeClient(std::filesystem::path minos_exe, std::string client_contract)
    : minos_exe_(std::move(minos_exe)), client_contract_(std::move(client_contract)) {}

ServeClient::~ServeClient() { stop(); }

void ServeClient::set_minos_executable(std::filesystem::path minos_exe) {
    std::lock_guard lock(mutex_);
    if (minos_exe_ != minos_exe) {
        minos_exe_ = std::move(minos_exe);
        stop_locked();
    }
}

void ServeClient::set_client_contract(std::string client_contract) {
    std::lock_guard lock(mutex_);
    if (client_contract_ != client_contract) {
        client_contract_ = std::move(client_contract);
        stop_locked();
    }
}

std::optional<BinaryFingerprint> ServeClient::probe_binary_locked() const {
    return compute_fingerprint(minos_exe_);
}

bool ServeClient::ensure_connected() {
    std::lock_guard lock(mutex_);
    const auto fp = probe_binary_locked();
    if (!fp) {
        stop_locked();
        state_ = ServeHandshakeState{};
        state_.error_code = "minos_binary_missing";
        return false;
    }
    if (proc_ != nullptr && active_binary_.has_value() && *active_binary_ == *fp &&
        state_.connected) {
        return true;
    }
    stop_locked();
    return spawn_and_handshake_locked();
}

void ServeClient::stop() {
    std::lock_guard lock(mutex_);
    stop_locked();
}

void ServeClient::stop_locked() {
    if (proc_ != nullptr) {
#ifdef _WIN32
        if (proc_->stdin_write != nullptr) {
            CloseHandle(proc_->stdin_write);
            proc_->stdin_write = nullptr;
        }
        if (proc_->stdout_read != nullptr) {
            CloseHandle(proc_->stdout_read);
            proc_->stdout_read = nullptr;
        }
        if (proc_->process != nullptr) {
            if (WaitForSingleObject(proc_->process, 500) == WAIT_TIMEOUT) {
                TerminateProcess(proc_->process, 1);
                WaitForSingleObject(proc_->process, 500);
            }
            CloseHandle(proc_->process);
            proc_->process = nullptr;
        }
#else
        if (proc_->stdin_write >= 0) {
            close(proc_->stdin_write);
            proc_->stdin_write = -1;
        }
        if (proc_->stdout_read >= 0) {
            close(proc_->stdout_read);
            proc_->stdout_read = -1;
        }
        if (proc_->pid > 0) {
            int status = 0;
            if (waitpid(proc_->pid, &status, WNOHANG) == 0) {
                kill(proc_->pid, SIGTERM);
                waitpid(proc_->pid, &status, 0);
            }
            proc_->pid = -1;
        }
#endif
        delete proc_;
        proc_ = nullptr;
    }
    active_binary_.reset();
    process_id_ = 0;
}

bool ServeClient::spawn_and_handshake_locked() {
    state_ = ServeHandshakeState{};
    const auto fp = probe_binary_locked();
    if (!fp) {
        state_.error_code = "minos_binary_missing";
        return false;
    }

    auto *handle = new ProcessHandle();
#ifdef _WIN32
    SECURITY_ATTRIBUTES sa{};
    sa.nLength = sizeof(sa);
    sa.bInheritHandle = TRUE;

    HANDLE stdin_read = nullptr;
    HANDLE stdin_write = nullptr;
    HANDLE stdout_read = nullptr;
    HANDLE stdout_write = nullptr;

    if (!CreatePipe(&stdin_read, &stdin_write, &sa, 0) ||
        !CreatePipe(&stdout_read, &stdout_write, &sa, 0)) {
        if (stdin_read != nullptr)
            CloseHandle(stdin_read);
        if (stdin_write != nullptr)
            CloseHandle(stdin_write);
        if (stdout_read != nullptr)
            CloseHandle(stdout_read);
        if (stdout_write != nullptr)
            CloseHandle(stdout_write);
        delete handle;
        state_.error_code = "serve_unavailable";
        return false;
    }
    SetHandleInformation(stdin_write, HANDLE_FLAG_INHERIT, 0);
    SetHandleInformation(stdout_read, HANDLE_FLAG_INHERIT, 0);

    STARTUPINFOW si{};
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdInput = stdin_read;
    si.hStdOutput = stdout_write;
    si.hStdError = GetStdHandle(STD_ERROR_HANDLE);

    PROCESS_INFORMATION pi{};
    std::wstring cmd = L"\"" + minos_exe_.wstring() + L"\" serve";
    const BOOL ok = CreateProcessW(nullptr, cmd.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW,
                                   nullptr, nullptr, &si, &pi);
    CloseHandle(stdin_read);
    CloseHandle(stdout_write);
    if (!ok) {
        CloseHandle(stdin_write);
        CloseHandle(stdout_read);
        delete handle;
        state_.error_code = "serve_unavailable";
        return false;
    }
    CloseHandle(pi.hThread);
    handle->process = pi.hProcess;
    handle->stdin_write = stdin_write;
    handle->stdout_read = stdout_read;
    process_id_ = static_cast<std::uint64_t>(pi.dwProcessId);
#else
    int in_pipe[2]{-1, -1};
    int out_pipe[2]{-1, -1};
    if (pipe(in_pipe) != 0 || pipe(out_pipe) != 0) {
        if (in_pipe[0] >= 0)
            close(in_pipe[0]);
        if (in_pipe[1] >= 0)
            close(in_pipe[1]);
        if (out_pipe[0] >= 0)
            close(out_pipe[0]);
        if (out_pipe[1] >= 0)
            close(out_pipe[1]);
        delete handle;
        state_.error_code = "serve_unavailable";
        return false;
    }
    const pid_t pid = fork();
    if (pid < 0) {
        close(in_pipe[0]);
        close(in_pipe[1]);
        close(out_pipe[0]);
        close(out_pipe[1]);
        delete handle;
        state_.error_code = "serve_unavailable";
        return false;
    }
    if (pid == 0) {
        dup2(in_pipe[0], STDIN_FILENO);
        dup2(out_pipe[1], STDOUT_FILENO);
        close(in_pipe[0]);
        close(in_pipe[1]);
        close(out_pipe[0]);
        close(out_pipe[1]);
        const std::string exe = minos_exe_.string();
        char *const argv[] = {const_cast<char *>(exe.c_str()), const_cast<char *>("serve"),
                              nullptr};
        execvp(exe.c_str(), argv);
        _exit(127);
    }
    close(in_pipe[0]);
    close(out_pipe[1]);
    handle->pid = pid;
    handle->stdin_write = in_pipe[1];
    handle->stdout_read = out_pipe[0];
    process_id_ = static_cast<std::uint64_t>(pid);
#endif

    proc_ = handle;
    active_binary_ = *fp;
    ++restart_count_;

    const std::string hello_req =
        "{\"contract\":" + json_escape(client_contract_) + ",\"op\":\"hello\"}";
    if (!write_line_locked(hello_req)) {
        stop_locked();
        state_.error_code = "serve_unavailable";
        return false;
    }
    const auto line = read_line_locked();
    if (!line) {
        stop_locked();
        state_.error_code = "serve_unavailable";
        return false;
    }
    const auto parsed = parse_json(*line);
    if (!parsed) {
        stop_locked();
        state_.error_code = "serve_invalid_response";
        return false;
    }
    const auto op = parsed->get_string("op");
    if (op == "hello") {
        state_.connected = true;
        state_.contract_compatible = true;
        state_.launch_allowed = true;
        state_.minos_version = std::string(parsed->get_string("minos_version").value_or(""));
        state_.families = std::string(parsed->get_string("families").value_or(""));
        if (const auto *range = parsed->get_array("contract_range");
            range != nullptr && range->size() >= 2 && (*range)[0].is_string() &&
            (*range)[1].is_string()) {
            state_.contract_range = {
                std::get<std::string>((*range)[0].data),
                std::get<std::string>((*range)[1].data),
            };
        }
        return true;
    }
    if (op == "error") {
        state_.connected = false;
        state_.contract_compatible = false;
        state_.launch_allowed = false;
        state_.error_code = std::string(parsed->get_string("code").value_or("serve_error"));
        state_.found_version = std::string(parsed->get_string("found").value_or(""));
        if (const auto *expected = parsed->get_array("expected");
            expected != nullptr && expected->size() >= 2 && (*expected)[0].is_string() &&
            (*expected)[1].is_string()) {
            state_.expected_range = {
                std::get<std::string>((*expected)[0].data),
                std::get<std::string>((*expected)[1].data),
            };
        }
        stop_locked();
        return false;
    }
    stop_locked();
    state_.error_code = "serve_invalid_response";
    return false;
}

bool ServeClient::write_line_locked(std::string_view line) {
    if (proc_ == nullptr) {
        return false;
    }
    std::string payload(line);
    if (payload.empty() || payload.back() != '\n') {
        payload.push_back('\n');
    }
#ifdef _WIN32
    std::size_t written = 0;
    while (written < payload.size()) {
        DWORD chunk = 0;
        const DWORD to_write = static_cast<DWORD>(payload.size() - written);
        if (!WriteFile(proc_->stdin_write, payload.data() + written, to_write, &chunk, nullptr) ||
            chunk == 0) {
            return false;
        }
        written += chunk;
    }
    return true;
#else
    std::size_t written = 0;
    while (written < payload.size()) {
        const ssize_t chunk =
            write(proc_->stdin_write, payload.data() + written, payload.size() - written);
        if (chunk <= 0) {
            return false;
        }
        written += static_cast<std::size_t>(chunk);
    }
    return true;
#endif
}

std::optional<std::string> ServeClient::read_line_locked() {
    if (proc_ == nullptr) {
        return std::nullopt;
    }
    while (true) {
        if (const auto nl = proc_->read_buffer.find('\n'); nl != std::string::npos) {
            std::string line = proc_->read_buffer.substr(0, nl);
            proc_->read_buffer.erase(0, nl + 1);
            if (!line.empty() && line.back() == '\r') {
                line.pop_back();
            }
            return line;
        }
        char buf[4096];
#ifdef _WIN32
        DWORD n = 0;
        if (!ReadFile(proc_->stdout_read, buf, sizeof(buf), &n, nullptr) || n == 0) {
            return std::nullopt;
        }
        proc_->read_buffer.append(buf, n);
#else
        const ssize_t n = read(proc_->stdout_read, buf, sizeof(buf));
        if (n <= 0) {
            return std::nullopt;
        }
        proc_->read_buffer.append(buf, static_cast<std::size_t>(n));
#endif
    }
}

std::optional<JsonValue> ServeClient::request_json(std::string_view json_line) {
    std::lock_guard lock(mutex_);
    const auto fp = probe_binary_locked();
    if (!fp) {
        stop_locked();
        state_ = ServeHandshakeState{};
        state_.error_code = "minos_binary_missing";
        return std::nullopt;
    }
    if (proc_ == nullptr || !active_binary_.has_value() || *active_binary_ != *fp ||
        !state_.connected) {
        stop_locked();
        if (!spawn_and_handshake_locked()) {
            return std::nullopt;
        }
    }
    if (!write_line_locked(json_line)) {
        stop_locked();
        state_.connected = false;
        state_.error_code = "serve_unavailable";
        return std::nullopt;
    }
    const auto resp_line = read_line_locked();
    if (!resp_line) {
        stop_locked();
        state_.connected = false;
        state_.error_code = "serve_unavailable";
        return std::nullopt;
    }
    return parse_json(*resp_line);
}

ServeHandshakeState ServeClient::state() const {
    std::lock_guard lock(mutex_);
    return state_;
}

std::uint64_t ServeClient::process_id() const noexcept {
    std::lock_guard lock(mutex_);
    return process_id_;
}

std::uint64_t ServeClient::restart_count() const noexcept {
    std::lock_guard lock(mutex_);
    return restart_count_;
}

} // namespace ayther::doki
