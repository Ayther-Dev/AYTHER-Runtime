#include <iostream>
#include <string_view>

int main(int argc, char **argv) {
    for (int i = 1; i < argc; ++i) {
        if (std::string_view{argv[i]} == "--qa-capabilities") {
            std::cout
                << R"(AYTHER_QA_CAPABILITIES {"schema":"1.0","runtime_version":"0.1.0-sim","engine_version":"0.1.0","contracts":{"engine":["1.0"],"runtime":["1.1"],"evidence":["2.0"],"hd_state":["1.0"]},"capabilities":["take_replay","pack_inventory","detector_ingress","selection_trace","playback_lifecycle","mixer_contributions","sample_alignment","output_capture","bounded_cancel","trace_integrity","visible_replay_v1","inspection_v1"],"limits":{"fact_bytes":65536,"batch_bytes":262144,"live_occurrences":256,"audio_channels":8,"sample_rate":192000,"cancel_milliseconds":2000}})"
                << '\n';
            return 0;
        }
    }
    return 1;
}
