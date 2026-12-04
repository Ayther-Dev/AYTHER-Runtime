#include "check_admission.h"
#include "execution_identity.h"
#include "provider_probe.h"
#include "request_summary_store.h"

#include <iostream>
#include <string>

namespace qa = ayther::minos;

namespace {

int fail(const std::string &msg) {
    std::cerr << "FAIL: " << msg << "\n";
    return 1;
}

} // namespace

// T-ID-2 (MD-308, RF-3.2, A-1): changing only version, binary, core option (config_digest),
// or Runtime produces distinct conditions_id and ExecutionIdentity; changing nothing produces
// the same.
int main() {
    qa::EffectiveRequest req;
    req.runtime = "C:/qa/ayther_runtime.exe";
    req.provider = "libretro";
    req.rom = "C:/roms/game.md";
    req.core = "C:/cores/gpgx.dll";

    qa::ProviderProbe base_probe;
    base_probe.ok = true;
    base_probe.provider = "libretro";
    base_probe.family = "gpgx";
    base_probe.declared_version = "1.7.4";
    base_probe.binary_digest = "bin_aaa";
    base_probe.config_digest = "cfg_111";

    const auto base_id = qa::build_execution_identity(base_probe, "rt_digest_1", "0.1.0");
    const auto base_cond = qa::check_conditions_id(req, {}, base_id);

    // Same inputs -> identical conditions_id and ExecutionIdentity
    const auto same_id = qa::build_execution_identity(base_probe, "rt_digest_1", "0.1.0");
    if (base_id != same_id || qa::check_conditions_id(req, {}, same_id) != base_cond) {
        return fail("T-ID-2: identical inputs must produce identical conditions_id");
    }

    // 1. Change only declared_version
    {
        auto p = base_probe;
        p.declared_version = "1.7.5";
        const auto id = qa::build_execution_identity(p, "rt_digest_1", "0.1.0");
        if (id == base_id || qa::check_conditions_id(req, {}, id) == base_cond) {
            return fail("T-ID-2: changing declared_version must change conditions_id");
        }
    }

    // 2. Change only binary_digest
    {
        auto p = base_probe;
        p.binary_digest = "bin_bbb";
        const auto id = qa::build_execution_identity(p, "rt_digest_1", "0.1.0");
        if (id == base_id || qa::check_conditions_id(req, {}, id) == base_cond) {
            return fail("T-ID-2: changing binary_digest must change conditions_id");
        }
    }

    // 3. Change only config_digest (core option)
    {
        auto p = base_probe;
        p.config_digest = "cfg_222";
        const auto id = qa::build_execution_identity(p, "rt_digest_1", "0.1.0");
        if (id == base_id || qa::check_conditions_id(req, {}, id) == base_cond) {
            return fail("T-ID-2: changing config_digest must change conditions_id");
        }
    }

    // 4. Change only Runtime digest / version
    {
        const auto id = qa::build_execution_identity(base_probe, "rt_digest_2", "0.1.0");
        if (id == base_id || qa::check_conditions_id(req, {}, id) == base_cond) {
            return fail("T-ID-2: changing runtime_digest must change conditions_id");
        }
    }

    // 5. Tessera backend_id included in CoreIdentity
    {
        qa::ProviderProbe ts1;
        ts1.ok = true;
        ts1.provider = "tessera";
        ts1.family = "tessera";
        ts1.declared_version = "0.2.0";
        ts1.binary_digest = "build_abc";
        ts1.config_digest = "cfg_xyz";
        ts1.backend_id = "megadrive";

        auto ts2 = ts1;
        ts2.backend_id = "sg1000";

        const auto id1 = qa::build_execution_identity(ts1, "rt_digest_1", "0.1.0");
        const auto id2 = qa::build_execution_identity(ts2, "rt_digest_1", "0.1.0");
        if (id1 == id2 ||
            qa::check_conditions_id(req, {}, id1) == qa::check_conditions_id(req, {}, id2)) {
            return fail("T-ID-2: changing Tessera backend_id must change ExecutionIdentity");
        }
    }

    // 6. T-ID-3 (MD-309, RF-3.9): 2.0 summary round-trips execution_identity.
    {
        qa::RequestSummaryDocument doc;
        doc.request_id = "req-id-3";
        doc.conditions_id = base_cond;
        doc.run_id = "run-id-3";
        doc.confirmed = true;
        doc.exit_code = 0;
        doc.linear_complete = true;
        doc.execution_identity = base_id;

        const std::string toml_text = qa::format_request_summary(doc);
        if (toml_text.find("[execution_identity]") == std::string::npos ||
            (toml_text.find("provider = 'libretro'") == std::string::npos &&
             toml_text.find("provider = \"libretro\"") == std::string::npos) ||
            (toml_text.find("family = 'gpgx'") == std::string::npos &&
             toml_text.find("family = \"gpgx\"") == std::string::npos)) {
            return fail("T-ID-3: formatted 2.0 summary missing execution_identity fields");
        }
        const auto parsed = qa::parse_request_summary(toml_text);
        const auto *roundtrip = std::get_if<qa::RequestSummaryDocument>(&parsed);
        if (roundtrip == nullptr || !roundtrip->execution_identity ||
            *roundtrip->execution_identity != base_id) {
            return fail("T-ID-3: parsed 2.0 summary did not preserve execution_identity");
        }
    }

    return 0;
}
