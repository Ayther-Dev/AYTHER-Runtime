// T-LEG-1..4 (MD-114..116, RF-1.7, RNF-4): read-only v1 evidence reader tests.
#include "campaign_audit.h"
#include "content_hash.h"
#include "fact_fragment_store.h"
#include "legacy/v1_reader.h"
#include "pcm_block_store.h"
#include "request_summary_store.h"

#include <array>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <string_view>
#include <variant>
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

std::string file_sha256_hex(const fs::path &path) {
    std::ifstream input{path, std::ios::binary};
    if (!input) {
        return {};
    }
    const std::string raw{std::istreambuf_iterator<char>{input}, std::istreambuf_iterator<char>{}};
    const auto id =
        qa::identify_content(std::as_bytes(std::span<const char>{raw.data(), raw.size()}));
    constexpr char hex[] = "0123456789abcdef";
    std::string out(64, '0');
    for (std::size_t i = 0; i < id.sha256.size(); ++i) {
        out[i * 2] = hex[id.sha256[i] >> 4U];
        out[i * 2 + 1] = hex[id.sha256[i] & 0x0fU];
    }
    return out;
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
    const fs::path run_dir = fixture_root / "runs" / "run-74f561fe78c479d77d060d2374747e64";
    const fs::path facts_path = run_dir / "fragments" / "facts-00000000000000000001.aqf";
    const fs::path pcm_path = run_dir / "audio" / "pcm-00000000000000000001.aqp";

    // T-LEG-2: record SHA-256 before reading.
    const std::string summary_sha_before = file_sha256_hex(summary_path);
    const std::string facts_sha_before = file_sha256_hex(facts_path);
    const std::string pcm_sha_before = file_sha256_hex(pcm_path);
    expect(summary_sha_before == "1f12be19c9dbef732d22792a856ee4fbfb981aa34dce151ac346749c36d3eae9",
           "T-LEG-2: summary fixture SHA-256 matches MD-003");
    expect(facts_sha_before == "3d06b4fee87ea06c1ff3b60366b527fe5dbb16d5d13a9143e4b90b57c1c4a7e6",
           "T-LEG-2: facts fixture SHA-256 matches MD-003");
    expect(pcm_sha_before == "664e6115779b83fa7f02997af08b5d7b97442ffad6452ca73db8b0ecfb565c9d",
           "T-LEG-2: pcm fixture SHA-256 matches MD-003");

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

    // MD-115 (T-LEG-1): read v1 AQF4 facts and AYTPCM01 PCM block + audit.
    const auto facts_result = qa::read_fact_fragment(facts_path);
    const auto *fragment = std::get_if<qa::StoredFactFragment>(&facts_result);
    expect(fragment != nullptr && fragment->facts.size() == 135U,
           "T-LEG-1: v1 AQF4 1.4 fragment yields 135 facts");

    const auto pcm_result = qa::read_pcm_block(pcm_path);
    const auto *pcm_block = std::get_if<qa::StoredPcmBlock>(&pcm_result);
    expect(pcm_block != nullptr && pcm_block->chunk.bytes.size() == 31744U,
           "T-LEG-1: v1 AYTPCM01 block yields 31744 PCM bytes");

    const auto audit =
        qa::audit_campaign_evidence(run_dir, "run-74f561fe78c479d77d060d2374747e64", 1U);
    const auto *audit_summary = std::get_if<qa::CampaignAuditSummary>(&audit);
    expect(audit_summary != nullptr && audit_summary->complete &&
               audit_summary->fact_fragments == 1U && audit_summary->facts == 135U &&
               audit_summary->pcm_blocks == 1U && audit_summary->pcm_bytes == 31744U &&
               audit_summary->query_route_complete,
           "T-LEG-1: audit on v1 fixture matches MD-003 reference");

    // T-LEG-2: SHA-256 unchanged after all reads.
    expect(file_sha256_hex(summary_path) == summary_sha_before,
           "T-LEG-2: summary SHA-256 unchanged");
    expect(file_sha256_hex(facts_path) == facts_sha_before, "T-LEG-2: facts SHA-256 unchanged");
    expect(file_sha256_hex(pcm_path) == pcm_sha_before, "T-LEG-2: pcm SHA-256 unchanged");

    // Unsupported 0.x summary version is rejected.
    const auto v0_rejected = qa::parse_request_summary("schema_version = 0\nschema_minor = 9\n");
    expect(std::holds_alternative<qa::RequestSummaryReadError>(v0_rejected) &&
               std::get<qa::RequestSummaryReadError>(v0_rejected) ==
                   qa::RequestSummaryReadError::unsupported_version,
           "T-LEG-3: summary 0.x rejected as unsupported_version");

    // T-LEG-3: 0.x PCM block in temporary copy -> evidence_version_unsupported + diagnostic.
    const fs::path scratch_root = fs::temp_directory_path() / "minos_legacy_v1_reader_test_scratch";
    std::error_code ec;
    fs::remove_all(scratch_root, ec);
    const fs::path v0_run = scratch_root / "v0_run";
    fs::create_directories(v0_run / "fragments", ec);
    fs::create_directories(v0_run / "audio", ec);
    fs::copy_file(facts_path, v0_run / "fragments" / facts_path.filename(), ec);
    {
        std::ifstream in{pcm_path, std::ios::binary};
        std::vector<char> buf{std::istreambuf_iterator<char>{in}, std::istreambuf_iterator<char>{}};
        if (buf.size() >= 12U) {
            buf[8] = 0; // major = 0
            buf[9] = 0;
            buf[10] = 9; // minor = 9
            buf[11] = 0;
        }
        std::ofstream out{v0_run / "audio" / pcm_path.filename(), std::ios::binary};
        out.write(buf.data(), static_cast<std::streamsize>(buf.size()));
    }
    const auto v0_audit =
        qa::audit_campaign_evidence(v0_run, "run-74f561fe78c479d77d060d2374747e64", 1U);
    expect(std::holds_alternative<qa::CampaignAuditError>(v0_audit) &&
               std::get<qa::CampaignAuditError>(v0_audit) ==
                   qa::CampaignAuditError::evidence_version_unsupported,
           "T-LEG-3: 0.9 PCM block yields evidence_version_unsupported");
    const auto diag =
        qa::legacy::format_unsupported_version_diagnostic("pcm_block", "0.9", "1.0,2.0");
    expect(diag.find("evidence_version_unsupported") != std::string::npos &&
               diag.find("found=0.9") != std::string::npos &&
               diag.find("supported=1.0,2.0") != std::string::npos,
           "T-LEG-3: diagnostic names found and supported versions");

    // T-LEG-4: truncated v1 fragment -> evidence_corrupt, no partial summary.
    const fs::path trunc_run = scratch_root / "trunc_run";
    fs::create_directories(trunc_run / "fragments", ec);
    fs::create_directories(trunc_run / "audio", ec);
    fs::copy_file(pcm_path, trunc_run / "audio" / pcm_path.filename(), ec);
    {
        std::ifstream in{facts_path, std::ios::binary};
        std::vector<char> buf{std::istreambuf_iterator<char>{in}, std::istreambuf_iterator<char>{}};
        if (buf.size() > 100U) {
            buf.resize(buf.size() - 20U);
        }
        std::ofstream out{trunc_run / "fragments" / facts_path.filename(), std::ios::binary};
        out.write(buf.data(), static_cast<std::streamsize>(buf.size()));
    }
    const auto trunc_audit =
        qa::audit_campaign_evidence(trunc_run, "run-74f561fe78c479d77d060d2374747e64", 1U);
    expect(std::holds_alternative<qa::CampaignAuditError>(trunc_audit) &&
               std::get<qa::CampaignAuditError>(trunc_audit) ==
                   qa::CampaignAuditError::evidence_corrupt,
           "T-LEG-4: truncated v1 fragment yields evidence_corrupt with no partial summary");
    fs::remove_all(scratch_root, ec);

    if (failures != 0) {
        std::cerr << failures << " failure(s)\n";
        return 1;
    }
    return 0;
}
