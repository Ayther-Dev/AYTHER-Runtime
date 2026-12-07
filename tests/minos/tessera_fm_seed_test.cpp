#include "fact_fragment_store.h"
#include "inspection_fact_builder.h"

#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

namespace qa = ayther::minos;
namespace fs = std::filesystem;

namespace {

int fail(const std::string &msg) {
    std::cerr << "FAIL: " << msg << "\n";
    return 1;
}

struct Anchor {
    std::string kind;
    std::uint64_t frame{};
    std::string signature;
    bool operator==(const Anchor &) const = default;
};

struct RunInspection {
    std::vector<Anchor> anchors;
    bool saw_timeline_compiled{};
    bool fm_seeded{};
    std::string fm_sidecar;
};

std::string quote_arg(const fs::path &p) { return "\"" + p.string() + "\""; }

RunInspection inspect_run_fragments(const fs::path &evidence_root) {
    RunInspection result;
    const fs::path runs_dir = evidence_root / "runs";
    std::vector<fs::path> fragment_paths;
    for (const auto &run_entry : fs::directory_iterator(runs_dir)) {
        if (!run_entry.is_directory()) {
            continue;
        }
        const fs::path frag_dir = run_entry.path() / "fragments";
        if (!fs::exists(frag_dir)) {
            continue;
        }
        for (const auto &frag : fs::directory_iterator(frag_dir)) {
            if (frag.path().extension() == ".aqf") {
                fragment_paths.push_back(frag.path());
            }
        }
    }
    std::sort(fragment_paths.begin(), fragment_paths.end());

    for (const auto &frag_path : fragment_paths) {
        const auto loaded = qa::read_fact_fragment(frag_path);
        const auto *stored = std::get_if<qa::StoredFactFragment>(&loaded);
        if (stored == nullptr) {
            continue;
        }
        for (const auto &fact : stored->facts) {
            if (const auto compiled = qa::read_timeline_compiled(fact)) {
                result.saw_timeline_compiled = true;
                result.fm_seeded = compiled->fm_seeded;
                result.fm_sidecar = compiled->fm_sidecar;
            }
            if (fact.kind == "detector_input" || fact.kind == "assignment_candidate" ||
                fact.kind == "assignment_selection" || fact.kind == "hd_playback_request" ||
                fact.kind == "hd_playback_decision" || fact.kind == "hd_playback_effect") {
                Anchor anchor;
                anchor.kind = fact.kind;
                anchor.frame = fact.frame_index.value.value_or(0U);
                for (const auto &field : fact.fields) {
                    if (field.name == "signature") {
                        if (const auto *s = std::get_if<std::string>(&field.value)) {
                            anchor.signature = *s;
                        } else if (const auto *u = std::get_if<std::uint64_t>(&field.value)) {
                            anchor.signature = std::to_string(*u);
                        }
                    }
                }
                result.anchors.push_back(std::move(anchor));
            }
        }
    }
    return result;
}

int run_minos_check(const fs::path &check_exe, const fs::path &runtime_exe, const fs::path &rom,
                    const fs::path &pack, const fs::path &trust, const fs::path &material_flag_arg,
                    const std::string &material_flag, const fs::path &output_dir,
                    const std::string &request_id) {
    std::ostringstream cmd;
    cmd << quote_arg(check_exe) << " check";
    cmd << " --runtime " << quote_arg(runtime_exe);
    cmd << " --provider tessera";
    cmd << " --rom " << quote_arg(rom);
    cmd << " --pack " << quote_arg(pack);
    cmd << " --trust-registry " << quote_arg(trust);
    cmd << " " << material_flag << " " << quote_arg(material_flag_arg);
    cmd << " --output " << quote_arg(output_dir);
    cmd << " --request-id " << request_id;
    cmd << " --language es";
#ifdef _WIN32
    // cmd /c requires outer quotes when the executable path is quoted.
    const std::string full = "\"" + cmd.str() + "\"";
    return std::system(full.c_str());
#else
    return std::system(cmd.str().c_str());
#endif
}

} // namespace

// T-FM-1 (MD-315, RF-3.8, RF-4.11): compares reference v9 take, Tessera v11 take, and
// FM-seeded bookmark; verifies `fm_seeded = true` in Tessera evidence and matching anchor
// sequences.
int main(const int argc, const char *const argv[]) {
    if (argc != 8) {
        std::cerr << "usage: minos_tessera_fm_seed_test <check_exe> <runtime_exe> <rom> "
                     "<ref_v9> <take_v11> <timeline_fm> <pack> (got "
                  << argc << ")\n";
        return 2;
    }
    const fs::path check_exe{argv[1]};
    const fs::path runtime_exe{argv[2]};
    const fs::path rom{argv[3]};
    const fs::path ref_v9{argv[4]};
    const fs::path take_v11{argv[5]};
    const fs::path timeline_fm{argv[6]};
    const fs::path pack{argv[7]};
    const fs::path trust = pack.parent_path() / "md004-tessera-trust.toml";
    const fs::path root = fs::temp_directory_path() / "ayther_minos_t_fm_1";
    fs::remove_all(root);
    fs::create_directories(root);

    const fs::path out_v9 = root / "v9";
    const fs::path out_v11 = root / "v11";
    const fs::path out_bm = root / "bookmark";

    if (run_minos_check(check_exe, runtime_exe, rom, pack, trust, ref_v9, "--take", out_v9,
                        "tfm1-v9") != 0) {
        return fail("reference v9 take check failed");
    }
    if (run_minos_check(check_exe, runtime_exe, rom, pack, trust, take_v11, "--take", out_v11,
                        "tfm1-v11") != 0) {
        return fail("tessera v11 take check failed");
    }
    if (run_minos_check(check_exe, runtime_exe, rom, pack, trust, timeline_fm, "--timeline", out_bm,
                        "tfm1-bm") != 0) {
        return fail("tessera FM-seeded bookmark check failed");
    }

    const auto res_v9 = inspect_run_fragments(out_v9);
    const auto res_v11 = inspect_run_fragments(out_v11);
    const auto res_bm = inspect_run_fragments(out_bm);

    if (!res_bm.saw_timeline_compiled || !res_bm.fm_seeded || res_bm.fm_sidecar != "present") {
        return fail("bookmark evidence did not report fm_seeded=true and fm_sidecar=present");
    }
    if (res_v9.anchors.empty()) {
        return fail("reference v9 take produced no anchor facts");
    }
    if (res_v11.anchors != res_v9.anchors) {
        return fail("tessera v11 anchor sequence differed from reference v9");
    }
    if (res_bm.anchors != res_v9.anchors) {
        return fail("FM-seeded bookmark anchor sequence differed from reference v9");
    }

    fs::remove_all(root);
    return 0;
}
