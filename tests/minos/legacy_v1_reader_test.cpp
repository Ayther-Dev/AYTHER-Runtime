// T-LEG-1..4 (MD-114..116, RF-1.7, RNF-4): read-only v1 evidence reader tests.
#include "legacy/v1_reader.h"
#include "request_summary_store.h"

#include <filesystem>
#include <iostream>
#include <string>
#include <string_view>
#include <variant>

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

} // namespace

int main(int argc, char **argv) {
    if (argc < 2) {
        std::cerr << "usage: minos_legacy_v1_reader_test <evidence_v1_root>\n";
        return 2;
    }
    const fs::path fixture_root{argv[1]};
    const fs::path summary_path =
        fixture_root / "requests" / "run-74f561fe78c479d77d060d2374747e64" / "request-summary.toml";

    // MD-114 (part of T-LEG-1): read v1.2 summary from MD-003 fixture.
    const auto read_result = qa::read_request_summary(summary_path);
    const auto *summary = std::get_if<qa::RequestSummaryDocument>(&read_result);
    expect(summary != nullptr, "v1.2 request-summary.toml decoded");
    if (summary != nullptr) {
        expect(summary->request_id == "evidence-v1-fixture", "request_id preserved");
        expect(summary->run_id == "run-74f561fe78c479d77d060d2374747e64", "run_id preserved");
        expect(summary->confirmed && summary->exit_code == 0 && summary->linear_complete,
               "summary outcome preserved");
        expect(summary->takes.size() == 2U, "two rows decoded (take + timeline)");
        if (summary->takes.size() == 2U) {
            expect(summary->takes[0].position == 0U && summary->takes[0].outcome == "complete" &&
                       summary->takes[0].playback == "natural_end" &&
                       summary->takes[0].traversal == "linear" &&
                       summary->takes[0].evidence == "complete",
                   "row 0 (take) matches reference");
            expect(summary->takes[1].position == 1U && summary->takes[1].kind == "timeline" &&
                       summary->takes[1].outcome == "complete" &&
                       summary->takes[1].playback == "natural_end",
                   "row 1 (timeline) matches reference");
        }
    }

    // Unsupported 0.x summary version is rejected.
    const auto v0_rejected = qa::parse_request_summary("schema_version = 0\nschema_minor = 9\n");
    expect(std::holds_alternative<qa::RequestSummaryReadError>(v0_rejected) &&
               std::get<qa::RequestSummaryReadError>(v0_rejected) ==
                   qa::RequestSummaryReadError::unsupported_version,
           "summary 0.x rejected as unsupported_version");

    if (failures != 0) {
        std::cerr << failures << " failure(s)\n";
        return 1;
    }
    return 0;
}
