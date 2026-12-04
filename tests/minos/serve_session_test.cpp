// T-DOKI-4, T-DOKI-5 & launch (MD-206, RF-2.3, RF-2.4): ServeSession material cache by
// (path, size, mtime), cooperative cancel within <= 100 ms, and `launch` CLI parity.
#include "doki_contract.h"

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <deque>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <mutex>
#include <sstream>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

namespace qa = ayther::minos;
namespace fs = std::filesystem;

namespace {

int failures = 0;

void expect(bool condition, std::string_view what) {
    if (!condition) {
        ++failures;
        std::cerr << "FAIL: " << what << '\n';
    }
}

class LiveLineStream final : public std::streambuf {
  public:
    void push_line(std::string line) {
        {
            std::lock_guard<std::mutex> lock(mutex_);
            queue_.push_back(std::move(line));
        }
        cv_.notify_one();
    }

    void close() {
        {
            std::lock_guard<std::mutex> lock(mutex_);
            closed_ = true;
        }
        cv_.notify_one();
    }

  protected:
    int_type underflow() override {
        if (gptr() < egptr()) {
            return traits_type::to_int_type(*gptr());
        }
        std::unique_lock<std::mutex> lock(mutex_);
        cv_.wait(lock, [this] { return !queue_.empty() || closed_; });
        if (queue_.empty()) {
            return traits_type::eof();
        }
        current_ = std::move(queue_.front());
        queue_.pop_front();
        setg(current_.data(), current_.data(), current_.data() + current_.size());
        return traits_type::to_int_type(*gptr());
    }

  private:
    std::mutex mutex_;
    std::condition_variable cv_;
    std::deque<std::string> queue_;
    std::string current_;
    bool closed_{false};
};

} // namespace

int main() {
    const fs::path scratch = fs::temp_directory_path() / "minos_serve_session_test";
    std::error_code ec;
    fs::remove_all(scratch, ec);
    fs::create_directories(scratch, ec);

    const fs::path rom = scratch / "game.md";
    const fs::path rt = scratch / "runtime.exe";
    const fs::path core = scratch / "core.dll";
    const fs::path take = scratch / "take.arp";
    {
        std::ofstream(rom) << "ROMDATA";
        std::ofstream(rt) << "RT";
        std::ofstream(core) << "CORE";
        std::ofstream(take) << "TAKE";
    }

    // T-DOKI-4: second validation of unchanged materials uses cache (read count stays 1).
    {
        std::atomic<bool> first_done{false};
        qa::ServeSession session{
            "0.1.0",
            {},
            [&](qa::ValidationLevel, std::uint64_t token, const qa::JsonFields &, std::string_view,
                const std::atomic<bool> &) {
                qa::ValidationResult res;
                res.contract = "1.0";
                res.token = token;
                res.ok = true;
                const auto sz = static_cast<std::uint64_t>(fs::file_size(rom));
                const auto mt = std::chrono::duration_cast<std::chrono::seconds>(
                                    fs::last_write_time(rom).time_since_epoch())
                                    .count();
                res.cacheable_materials.push_back({rom.string(), sz, mt, "abc"});
                first_done.store(true);
                return res;
            }};

        LiveLineStream buf;
        std::istream in{&buf};
        std::ostringstream out;
        std::thread server([&]() { session.run(in, out); });

        const std::string req_base =
            "{\"contract\":\"1.0\",\"op\":\"validate\",\"level\":\"materials\",\"token\":";
        const std::string req_tail =
            ",\"request\":{\"runtime\":[\"" + qa::json_escape(rt.string()) + "\"],\"rom\":[\"" +
            qa::json_escape(rom.string()) + "\"],\"core\":[\"" + qa::json_escape(core.string()) +
            "\"],\"take\":[\"" + qa::json_escape(take.string()) + "\"],\"output\":[\"" +
            qa::json_escape((scratch / "out").string()) + "\"]}}\n";

        buf.push_line(req_base + "1" + req_tail);
        while (!first_done.load()) {
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(15));
        buf.push_line(req_base + "2" + req_tail);
        buf.close();
        server.join();

        expect(session.material_read_count() == 1U,
               "T-DOKI-4: unchanged materials hit cache without re-reading ROM");
        expect(out.str().find("\"token\":2") != std::string::npos,
               "T-DOKI-4: cached response carries new token");
    }

    // T-DOKI-5: `cancel` terminates an in-flight material validation in <= 100 ms.
    {
        std::atomic<bool> worker_started{false};
        qa::ServeSession session{"0.1.0",
                                 {},
                                 [&](qa::ValidationLevel, std::uint64_t token,
                                     const qa::JsonFields &, std::string_view,
                                     const std::atomic<bool> &cancelled) {
                                     worker_started.store(true);
                                     while (!cancelled.load()) {
                                         std::this_thread::sleep_for(std::chrono::milliseconds(1));
                                     }
                                     qa::ValidationResult res;
                                     res.contract = "1.0";
                                     res.token = token;
                                     res.ok = false;
                                     return res;
                                 }};

        LiveLineStream buf;
        std::istream in{&buf};
        std::ostringstream out;
        std::thread server([&]() { session.run(in, out); });

        buf.push_line(
            "{\"contract\":\"1.0\",\"op\":\"validate\",\"level\":\"materials\",\"token\":18,"
            "\"request\":{\"runtime\":[\"r\"],\"rom\":[\"g\"],\"take\":[\"t\"],\"output\":[\"o\"]}}"
            "\n");
        while (!worker_started.load()) {
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        const auto t0 = std::chrono::steady_clock::now();
        buf.push_line("{\"contract\":\"1.0\",\"op\":\"cancel\",\"token\":18}\n");
        buf.close();
        server.join();
        const auto elapsed_ms = std::chrono::duration_cast<std::chrono::milliseconds>(
                                    std::chrono::steady_clock::now() - t0)
                                    .count();
        expect(elapsed_ms <= 100, "T-DOKI-5: cancel completes in <= 100 ms");
        expect(out.str().find("\"op\":\"cancel\",\"token\":18,\"cancelled\":true") !=
                   std::string::npos,
               "T-DOKI-5: cancel response emitted");
    }

    // Launch forwards exact CLI arguments.
    {
        std::vector<std::string> captured_args;
        qa::ServeSession session{"0.1.0", {}, {}, [&](const std::vector<std::string> &args) -> int {
                                     captured_args = args;
                                     return 0;
                                 }};
        std::istringstream in{
            "{\"contract\":\"1.0\",\"op\":\"launch\",\"request\":{\"runtime\":[\"rt.exe\"],"
            "\"rom\":[\"g.md\"],\"take\":[\"a.arp\",\"b.arp\"],\"output\":[\"out\"]}}\n"};
        std::ostringstream out;
        session.run(in, out);
        expect(captured_args.size() == 10U && captured_args[0] == "--runtime" &&
                   captured_args[1] == "rt.exe" &&
                   out.str().find("\"exit_code\":0") != std::string::npos,
               "MD-206: launch forwards exact CLI args and returns exit_code");
    }

    fs::remove_all(scratch, ec);
    if (failures != 0) {
        std::cerr << failures << " failure(s)\n";
        return 1;
    }
    return 0;
}
