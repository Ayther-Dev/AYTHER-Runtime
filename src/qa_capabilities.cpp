#include "qa_capabilities.h"

#include "version_info.h"

#if defined(AYTHER_AUDIO_QA_ENGINE_PACKAGE)
#include <ayther/engine/audio_observer.hpp>
#endif
#if defined(AYTHER_TESSERA_NATIVE_PROVIDER) && AYTHER_TESSERA_NATIVE_PROVIDER
#include <ayther/engine/native_emulation.hpp>
#include <vector>
#endif

#if defined(AYTHER_RUNTIME_QA)
#include "capabilities.h"
#include "contract_version.h"
#if __has_include(<ayther/ayther_recording.h>)
#include <ayther/ayther_recording.h> // AYTHER_RECORDING_TAKE_ID (Engine spec 007)
#endif
#endif

#include <string>

namespace ayther::runtime {

#if defined(AYTHER_RUNTIME_QA)
namespace {

void append_version(std::string &report, const ayther::minos::ContractVersion version) {
    report.append("[\"");
    report.append(std::to_string(version.major));
    report.push_back('.');
    report.append(std::to_string(version.minor));
    report.append("\"]");
}

} // namespace
#endif

std::string qa_capabilities_report() {
    std::string report{R"({"schema":"1.0","runtime_version":")"};
    report.append(runtime_version);
    report.append(R"(","engine_version":")");
    report.append(linked_engine_version());
    report.append(R"(","contracts":{)");
#if defined(AYTHER_AUDIO_QA_ENGINE_PACKAGE)
    const auto observation = ayther::engine::audio_observation::contract_version;
    report.append(R"("engine_observation":")");
    report.append(std::to_string(observation.major));
    report.push_back('.');
    report.append(std::to_string(observation.minor));
    report.push_back('"');
#endif
#if defined(AYTHER_RUNTIME_QA)
    report.clear();
    report.append(R"({"schema":"1.0","runtime_version":")");
    report.append(runtime_version);
    report.append(R"(","engine_version":")");
    report.append(linked_engine_version());
    report.append(R"(","contracts":{"engine":)");
    append_version(report, ayther::minos::engine_contract_version);
    // Spec 012 (RF-1.4, RNF-4): Minos/Runtime protocol 2.0.
    report.append(R"(,"runtime":["2.0"])");
    report.append(R"(,"evidence":)");
    append_version(report, ayther::minos::evidence_schema_version);
    report.append(R"(,"hd_state":)");
    append_version(report, ayther::minos::hd_state_schema_version);
    report.append(R"(},"capabilities":[)");
    for (std::size_t index{}; index < ayther::minos::required_capabilities.size(); ++index) {
        if (index != 0U) {
            report.push_back(',');
        }
        report.push_back('"');
        report.append(ayther::minos::required_capabilities[index]);
        report.push_back('"');
    }
    const auto &limits = ayther::minos::required_limits;
    // Spec 006 (RF-4.4): pad timelines drive the game instead of a take; (RF-7.3): the
    // window can close itself after the natural end.
    report.append(
        R"(,"visible_replay_v1","inspection_v1","timeline_replay_v1","close_at_end_v1","provider_libretro_v1","compile_fps_v1","frame_digests_v1")");
#if defined(AYTHER_TESSERA_NATIVE_PROVIDER) && AYTHER_TESSERA_NATIVE_PROVIDER
    {
        std::vector<ayther::engine::NativeBackendInfo> backends;
        if (ayther::engine::NativeEmulation::backends(backends).code == 0 && !backends.empty()) {
            report.append(R"(,"provider_tessera_v1")");
        }
    }
#endif
#if defined(AYTHER_RECORDING_TAKE_ID)
    // Engine spec 007: this Runtime's Engine loads takes of format 10 (embedded take id).
    report.append(R"(,"take_format_v10")");
#endif
#if defined(AYTHER_RECORDING_PROVENANCE)
    // Engine spec 008 / Spec 012 (RF-3.7): this Runtime's Engine loads v11 provenance takes.
    report.append(R"(,"take_format_v11")");
#endif
    report.append(R"(],"limits":{"fact_bytes":)");
    report.append(std::to_string(limits.fact_bytes));
    report.append(R"(,"batch_bytes":)");
    report.append(std::to_string(limits.batch_bytes));
    report.append(R"(,"live_occurrences":)");
    report.append(std::to_string(limits.live_occurrences));
    report.append(R"(,"audio_channels":)");
    report.append(std::to_string(limits.audio_channels));
    report.append(R"(,"sample_rate":)");
    report.append(std::to_string(limits.sample_rate));
    report.append(R"(,"cancel_milliseconds":)");
    report.append(std::to_string(limits.cancel_milliseconds));
    report.append("}}");
#else
    report.append(R"(},"capabilities":[]})");
#endif
    return report;
}

} // namespace ayther::runtime
