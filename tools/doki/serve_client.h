#pragma once

#include "doki_json.h"

#include <cstdint>
#include <filesystem>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace ayther::doki {

struct ServeHandshakeState {
    bool connected{};
    bool contract_compatible{};
    bool launch_allowed{};
    std::string minos_version;
    std::pair<std::string, std::string> contract_range;
    std::string families;
    std::string error_code;
    std::pair<std::string, std::string> expected_range;
    std::string found_version;
};

struct BinaryFingerprint {
    std::filesystem::path path;
    std::uintmax_t size{};
    std::int64_t mtime_ns{};

    [[nodiscard]] bool operator==(const BinaryFingerprint &other) const noexcept = default;
};

[[nodiscard]] std::filesystem::path
discover_minos_executable(const std::filesystem::path &doki_directory = {});

class ServeClient final {
  public:
    explicit ServeClient(std::filesystem::path minos_exe = {}, std::string client_contract = "1.0");
    ~ServeClient();

    ServeClient(const ServeClient &) = delete;
    ServeClient &operator=(const ServeClient &) = delete;

    void set_minos_executable(std::filesystem::path minos_exe);
    void set_client_contract(std::string client_contract);

    [[nodiscard]] const std::filesystem::path &minos_executable() const noexcept {
        return minos_exe_;
    }

    // Spawns `minos serve` if not running or if the Minos binary path/size/mtime changed,
    // then performs the `hello` handshake.
    bool ensure_connected();
    void stop();

    [[nodiscard]] std::optional<JsonValue> request_json(std::string_view json_line);

    [[nodiscard]] ServeHandshakeState state() const;
    [[nodiscard]] std::uint64_t process_id() const noexcept;
    [[nodiscard]] std::uint64_t restart_count() const noexcept;

  private:
    struct ProcessHandle;

    bool spawn_and_handshake_locked();
    void stop_locked();
    bool write_line_locked(std::string_view line);
    std::optional<std::string> read_line_locked();
    [[nodiscard]] std::optional<BinaryFingerprint> probe_binary_locked() const;

    mutable std::mutex mutex_;
    std::filesystem::path minos_exe_;
    std::string client_contract_;
    std::optional<BinaryFingerprint> active_binary_;
    ServeHandshakeState state_;
    std::uint64_t process_id_{};
    std::uint64_t restart_count_{};
    ProcessHandle *proc_{nullptr};
};

} // namespace ayther::doki
