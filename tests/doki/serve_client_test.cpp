#include "serve_client.h"

#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <string>

namespace {

int fail(const std::string &msg) {
    std::cerr << "FAIL: " << msg << "\n";
    return 1;
}

} // namespace

int main(int argc, char **argv) {
    if (argc < 2) {
        return fail("usage: doki_serve_client_tests <minos-exe>");
    }
    const std::filesystem::path minos_exe = argv[1];

    // 1. Handshake `hello` with valid contract 1.0
    {
        ayther::doki::ServeClient client(minos_exe);
        if (!client.ensure_connected()) {
            return fail("expected ensure_connected() to succeed");
        }
        const auto st = client.state();
        if (!st.connected || !st.contract_compatible || !st.launch_allowed) {
            return fail("expected connected, contract_compatible, and launch_allowed");
        }
        if (st.minos_version.empty()) {
            return fail("expected non-empty minos_version");
        }
        if (st.contract_range.first != "1.0" || st.contract_range.second != "1.0") {
            return fail("expected contract_range [1.0, 1.0]");
        }
        if (st.families != "1.0") {
            return fail("expected families 1.0");
        }
    }

    // 2. Restart when binary mtime or path changes
    {
        const auto bin_dir = minos_exe.parent_path();
        const auto copy1 = bin_dir / ("test_copy1_" + minos_exe.filename().string());
        const auto copy2 = bin_dir / ("test_copy2_" + minos_exe.filename().string());
        struct Cleanup {
            std::filesystem::path p1, p2;
            ~Cleanup() {
                std::error_code ec;
                std::filesystem::remove(p1, ec);
                std::filesystem::remove(p2, ec);
            }
        } cleanup{copy1, copy2};
        std::filesystem::copy_file(minos_exe, copy1,
                                   std::filesystem::copy_options::overwrite_existing);
        std::filesystem::copy_file(minos_exe, copy2,
                                   std::filesystem::copy_options::overwrite_existing);

        ayther::doki::ServeClient client(copy1);
        if (!client.ensure_connected()) {
            return fail("expected connect to copy1: " + client.state().error_code);
        }
        const auto pid1 = client.process_id();
        const auto restarts1 = client.restart_count();
        if (pid1 == 0 || restarts1 != 1) {
            return fail("expected pid1 != 0 and restart_count == 1");
        }

        // Calling ensure_connected again without changes must not restart
        if (!client.ensure_connected() || client.restart_count() != 1 ||
            client.process_id() != pid1) {
            return fail("unexpected restart without binary change");
        }

        // Touch mtime of copy1 -> must detect change and restart
        const auto old_time = std::filesystem::last_write_time(copy1);
        std::filesystem::last_write_time(copy1, old_time + std::chrono::seconds(10));
        if (!client.ensure_connected()) {
            return fail("expected reconnect after mtime change");
        }
        if (client.restart_count() != 2 || client.process_id() == 0) {
            return fail("expected restart_count == 2 after mtime change");
        }

        // Change path to copy2 -> must restart
        client.set_minos_executable(copy2);
        if (!client.ensure_connected() || client.restart_count() != 3) {
            return fail("expected restart_count == 3 after path change");
        }
        client.stop();
    }

    // 3. Out-of-range contract disables launch
    {
        ayther::doki::ServeClient client(minos_exe, "2.0");
        if (client.ensure_connected()) {
            return fail("expected contract 2.0 handshake to fail");
        }
        const auto st = client.state();
        if (st.connected || st.contract_compatible || st.launch_allowed) {
            return fail("expected launch_allowed=false on contract mismatch");
        }
        if (st.error_code != "contract_version_unsupported") {
            return fail("expected contract_version_unsupported, got: " + st.error_code);
        }
        if (st.expected_range.first != "1.0" || st.expected_range.second != "1.0" ||
            st.found_version != "2.0") {
            return fail("expected expected_range=[1.0,1.0] and found_version=2.0");
        }
    }

    // 4. Missing binary disables launch
    {
        ayther::doki::ServeClient client(std::filesystem::temp_directory_path() /
                                         "nonexistent_minos_binary_12345.exe");
        if (client.ensure_connected()) {
            return fail("expected missing binary to fail");
        }
        const auto st = client.state();
        if (st.launch_allowed || st.error_code != "minos_binary_missing") {
            return fail("expected minos_binary_missing and launch_allowed=false");
        }
    }

    return 0;
}
