#include "check_option_descriptors.h"
#include "check_options.h"
#include "effective_values.h"
#include "request_preflight.h"

#include <algorithm>
#include <filesystem>
#include <iostream>
#include <string>
#include <vector>

namespace qa = ayther::minos;

namespace {

int fail(const std::string &msg) {
    std::cerr << "FAIL: " << msg << "\n";
    return 1;
}

} // namespace

// T-ID-1 (MD-301): `--provider` published in `describe`, D-12 omits unimplemented
// `--native-option`, `provider_conflict` on `--core` before creating output, and implicit
// core sources apply only to libretro.
int main() {
    // 1. `describe` publishes `--provider` and omits unimplemented `--native-option` (D-12).
    {
        const std::string json = qa::format_describe_json();
        if (json.find("\"id\":\"provider\"") == std::string::npos ||
            json.find("\"flag\":\"--provider\"") == std::string::npos ||
            json.find("\"libretro\"") == std::string::npos ||
            json.find("\"tessera\"") == std::string::npos) {
            return fail("describe JSON missing --provider");
        }
        if (json.find("--native-option") != std::string::npos) {
            return fail("D-12: describe JSON must not publish unimplemented --native-option");
        }
    }

    // 2. T-ID-1: `--provider tessera --core foo.dll` fails with `provider_conflict` on `--core`
    // before creating `--output`.
    {
        const auto temp_out =
            std::filesystem::temp_directory_path() / "ayther_t_id_1_provider_conflict_out";
        std::filesystem::remove_all(temp_out);

        const std::string out_str = temp_out.string();
        const std::vector<std::string_view> args = {
            "--runtime", "C:/missing/runtime.exe", "--provider", "tessera",
            "--rom",     "C:/missing/game.md",     "--core",     "C:/missing/core.dll",
            "--take",    "C:/missing/a.ayr",       "--output",   out_str};

        const auto form = qa::validate_form(args);
        const bool has_conflict_form =
            std::any_of(form.issues.begin(), form.issues.end(), [](const qa::FieldIssue &issue) {
                return issue.field == "--core" && issue.code == "provider_conflict";
            });
        if (!has_conflict_form) {
            return fail("T-ID-1: validate_form did not report provider_conflict on --core");
        }
        if (std::filesystem::exists(temp_out)) {
            std::filesystem::remove_all(temp_out);
            return fail("T-ID-1: output directory was created despite provider_conflict");
        }
    }

    // 3. Implicit core sources apply to libretro and are NOT added to tessera.
    {
        qa::CheckOptions libretro_opts;
        libretro_opts.runtime = "C:/qa/ayther_runtime.exe";
        libretro_opts.rom = "C:/roms/game.md";
        libretro_opts.takes = {"C:/takes/a.ayr"};
        libretro_opts.output = "C:/out";
        libretro_opts.provider = "libretro";

        qa::ConditionSources sources;
        sources.environment_core = "C:/cores/env_gpgx.dll";

        const auto lr_res = qa::resolve_effective_request(libretro_opts, sources);
        const auto *lr_eff = std::get_if<qa::EffectiveRequest>(&lr_res);
        if (lr_eff == nullptr || lr_eff->core != "C:/cores/env_gpgx.dll") {
            return fail("libretro must preserve implicit environment_core");
        }

        qa::CheckOptions tessera_opts = libretro_opts;
        tessera_opts.provider = "tessera";
        tessera_opts.given = {"--provider"};
        const auto ts_res = qa::resolve_effective_request(tessera_opts, sources);
        const auto *ts_eff = std::get_if<qa::EffectiveRequest>(&ts_res);
        if (ts_eff == nullptr) {
            return fail("tessera without --core must resolve without core_unresolved");
        }
        if (!ts_eff->core.empty() || qa::find_effective_value(*ts_eff, "core") != nullptr) {
            return fail("tessera must not receive an implicit core");
        }

        // Explicit --core with tessera produces provider_conflict in resolve_effective_request.
        tessera_opts.core = "C:/cores/explicit.dll";
        tessera_opts.given.push_back("--core");
        const auto conflict_res = qa::resolve_effective_request(tessera_opts, sources);
        const auto *conflict_issues = std::get_if<std::vector<qa::EffectiveIssue>>(&conflict_res);
        if (conflict_issues == nullptr ||
            std::none_of(conflict_issues->begin(), conflict_issues->end(),
                         [](const qa::EffectiveIssue &issue) {
                             return issue.field == "--core" && issue.code == "provider_conflict";
                         })) {
            return fail("T-ID-1: resolve_effective_request must report provider_conflict");
        }
    }

    return 0;
}
