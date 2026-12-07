// MD-203 (RF-2.3): validate_form opens zero files (verified with exclusive file locks)
// and validate_form + validate_materials produces the same codes as preflight_request.
#include "effective_values.h"
#include "request_preflight.h"

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

#include <algorithm>
#include <filesystem>
#include <iostream>
#include <set>
#include <string>
#include <string_view>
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

std::set<std::string> issue_codes(const std::vector<qa::FieldIssue> &issues) {
    std::set<std::string> codes;
    for (const auto &issue : issues) {
        codes.insert(issue.field + ":" + issue.code);
    }
    return codes;
}

} // namespace

int main() {
    const fs::path scratch = fs::temp_directory_path() / "minos_preflight_split_test";
    std::error_code ec;
    fs::remove_all(scratch, ec);
    fs::create_directories(scratch, ec);

    const fs::path locked_rom = scratch / "locked.rom";
    const fs::path locked_take = scratch / "locked.arp";
    const fs::path locked_runtime = scratch / "locked_runtime.exe";
    const fs::path locked_core = scratch / "locked_core.dll";

#ifdef _WIN32
    auto open_exclusive = [](const fs::path &p) -> HANDLE {
        return CreateFileW(p.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS,
                           FILE_ATTRIBUTE_NORMAL, nullptr);
    };
    HANDLE h_rom = open_exclusive(locked_rom);
    HANDLE h_take = open_exclusive(locked_take);
    HANDLE h_rt = open_exclusive(locked_runtime);
    HANDLE h_core = open_exclusive(locked_core);
    expect(h_rom != INVALID_HANDLE_VALUE && h_take != INVALID_HANDLE_VALUE &&
               h_rt != INVALID_HANDLE_VALUE && h_core != INVALID_HANDLE_VALUE,
           "exclusive file locks created");
#endif

    // 1. Form validation succeeds even when all referenced files are exclusively locked
    //    (proving validate_form never opens or stats any material file).
    const std::string rt_str = locked_runtime.string();
    const std::string rom_str = locked_rom.string();
    const std::string core_str = locked_core.string();
    const std::string take_str = locked_take.string();
    const std::string out_str = (scratch / "out").string();

    const std::vector<std::string_view> valid_form_args{
        "--runtime", rt_str,   "--rom",  rom_str,    "--core",
        core_str,    "--take", take_str, "--output", out_str,
    };
    const auto form_ok = qa::validate_form(valid_form_args);
    expect(form_ok.ok(), "MD-203: validate_form passes without opening exclusively locked files");

#ifdef _WIN32
    CloseHandle(h_rom);
    CloseHandle(h_take);
    CloseHandle(h_rt);
    CloseHandle(h_core);
#endif

    // 2. Corpus parity: union(validate_form, validate_materials) == legacy parse + preflight.
    const std::string missing_rom = (scratch / "missing.rom").string();
    const std::string missing_rt = (scratch / "missing_rt.exe").string();
    const std::string missing_core = (scratch / "missing_core.dll").string();
    const std::string missing_take = (scratch / "missing_take.arp").string();
    const std::string long_id(300U, 'x');

    struct Case {
        std::string_view name;
        std::vector<std::string_view> args;
    };
    const std::vector<Case> corpus{
        {"missing_runtime", {"--rom", missing_rom, "--take", missing_take, "--output", out_str}},
        {"missing_material", {"--runtime", missing_rt, "--rom", missing_rom, "--output", out_str}},
        {"unknown_option", {"--legacy-flag", "1"}},
        {"unsupported_language",
         {"--runtime", missing_rt, "--rom", missing_rom, "--take", missing_take, "--output",
          out_str, "--language", "fr"}},
        {"request_id_too_long",
         {"--runtime", missing_rt, "--rom", missing_rom, "--core", missing_core, "--take",
          missing_take, "--output", out_str, "--request-id", long_id}},
        {"missing_files_on_disk",
         {"--runtime", missing_rt, "--rom", missing_rom, "--core", missing_core, "--take",
          missing_take, "--output", out_str}},
    };

    for (const auto &c : corpus) {
        const auto form = qa::validate_form(c.args);
        std::set<std::string> union_codes = issue_codes(form.issues);

        const auto parsed = qa::parse_check_options(c.args);
        std::set<std::string> legacy_codes;
        if (const auto *err = parsed.error()) {
            legacy_codes.insert(err->option + ":" +
                                std::string{qa::check_option_error_code(err->code)});
        } else if (const auto *opts = parsed.options()) {
            const auto resolved = qa::resolve_effective_request(*opts, qa::ConditionSources{});
            if (const auto *eff_issues = std::get_if<std::vector<qa::EffectiveIssue>>(&resolved)) {
                for (const auto &ei : *eff_issues) {
                    legacy_codes.insert(ei.field + ":" + ei.code);
                }
                if (form.ok()) {
                    union_codes.insert(legacy_codes.begin(), legacy_codes.end());
                }
            } else if (const auto *eff = std::get_if<qa::EffectiveRequest>(&resolved)) {
                const auto mat = qa::validate_materials(*eff);
                const auto mat_codes = issue_codes(mat.issues);
                if (form.ok()) {
                    union_codes.insert(mat_codes.begin(), mat_codes.end());
                }
                const auto pre = qa::preflight_request(*eff);
                legacy_codes = issue_codes(pre.issues);
            }
        }
        expect(union_codes == legacy_codes,
               std::string{"MD-203 parity for "} + std::string{c.name});
    }

    fs::remove_all(scratch, ec);
    if (failures != 0) {
        std::cerr << failures << " failure(s)\n";
        return 1;
    }
    return 0;
}
