#include <array>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <map>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

std::string quote(const std::string &path) { return '"' + path + '"'; }

std::string run(const std::string &runtime, const std::string &arguments,
                const std::filesystem::path &report, int &code) {
    const auto command =
        '"' + quote(runtime) + " " + arguments + " > " + quote(report.string()) + " 2>&1\"";
    code = std::system(command.c_str());
    std::ifstream input(report, std::ios::binary);
    return {std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>()};
}

void require(bool condition, const std::string &message) {
    if (!condition)
        throw std::runtime_error(message);
}

std::map<std::string, std::string> fields(const std::string &line) {
    std::istringstream input(line);
    std::map<std::string, std::string> result;
    std::string word;
    input >> word;
    while (input >> word) {
        const auto separator = word.find('=');
        if (separator != std::string::npos)
            result[word.substr(0, separator)] = word.substr(separator + 1);
    }
    return result;
}

std::string slurp(const std::filesystem::path &path) {
    std::ifstream input(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>()};
}

/// Spec 008 (TP-304.3): the session path of --provider tessera presents through
/// the same Vulkan swapchain, post-process shaders, hd_compose and F12 capture
/// as libretro. Each variant captures frame 20 of FX-02 into its own APPDATA;
/// the original image does not depend on the shaders or on hd_compose.
int present_variants(const std::string &runtime, const std::string &rom) {
    const auto root = std::filesystem::temp_directory_path() /
                      ("ayther-tessera-present-" +
                       std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    const std::array<std::pair<const char *, const char *>, 3> variants{{
        {"shaders", ""},
        {"no_shaders", " --no-shaders"},
        {"hd_compose", " --hd-compose"},
    }};
    std::vector<std::string> originals;
    for (const auto &[name, extra] : variants) {
        const auto data = root / name;
        std::filesystem::create_directories(data);
        _putenv_s("APPDATA", data.string().c_str());
        int code = -1;
        const auto output =
            run(runtime,
                "--provider tessera --rom " + quote(rom) + " --frames 30 --capture-at 20" + extra,
                root / (std::string(name) + ".txt"), code);
        require(code == 0, std::string(name) + ": Runtime failed: " + output);
        require(output.find("\"emulator_id\":\"tessera\"") != std::string::npos,
                std::string(name) + ": the session is not Tessera");
        require(output.find("[PlayerOverlay] ready") != std::string::npos,
                std::string(name) + ": the overlay did not start");
        const auto captures = data / "Ayther" / "runtime" / "capturas";
        std::filesystem::path stem;
        for (const auto &entry : std::filesystem::directory_iterator(captures))
            if (entry.path().extension() == ".json")
                stem = entry.path().parent_path() / entry.path().stem();
        require(!stem.empty(), std::string(name) + ": no capture written");
        for (const char *suffix : {"-original.png", "-ayther.png", "-split.png"})
            require(std::filesystem::file_size(stem.string() + suffix) > 0,
                    std::string(name) + ": capture image missing: " + suffix);
        require(slurp(stem.string() + ".json").find("\"capture\": \"ayther.compare\"") !=
                    std::string::npos,
                std::string(name) + ": capture metadata is not ayther.compare");
        originals.push_back(slurp(stem.string() + "-original.png"));
    }
    require(originals[0] == originals[1] && originals[0] == originals[2],
            "The original capture changed with the shaders or hd_compose");
    std::error_code ignored;
    std::filesystem::remove_all(root, ignored);
    std::cout << "Native Runtime Tessera presentation (shaders, no shaders, hd_compose, capture) "
                 "passed\n";
    return 0;
}

struct CrossRun {
    std::string output, original, composed;
};

/// One Runtime run of the FX-03 ROM with `provider_args`, the pack and its
/// registry, capturing frame 30 without the post-process into its own APPDATA.
CrossRun cross_run(const std::string &runtime, const std::string &provider_args,
                   const std::string &rom, const std::string &pack, const std::string &registry,
                   const std::filesystem::path &data) {
    std::filesystem::create_directories(data);
    _putenv_s("APPDATA", data.string().c_str());
    int code = -1;
    CrossRun result;
    result.output = run(runtime,
                        provider_args + " --rom " + quote(rom) + " --pack " + quote(pack) +
                            " --trust-registry " + quote(registry) +
                            " --frames 40 --capture-at 30 --no-shaders",
                        data / "output.txt", code);
    require(code == 0, "Runtime failed: " + result.output);
    std::filesystem::path stem;
    for (const auto &entry :
         std::filesystem::directory_iterator(data / "Ayther" / "runtime" / "capturas"))
        if (entry.path().extension() == ".json")
            stem = entry.path().parent_path() / entry.path().stem();
    require(!stem.empty(), "no capture written");
    result.original = slurp(stem.string() + "-original.png");
    result.composed = slurp(stem.string() + "-ayther.png");
    return result;
}

/// "N/N resident, 0 over budget, 0 missing" of the session-start prewarm.
std::string prewarm_counts(const std::string &output) {
    const auto at = output.find("HD textures prewarmed (session start): ");
    if (at == std::string::npos)
        return {};
    const auto begin = at + std::string("HD textures prewarmed (session start): ").size();
    const auto end = output.find(" missing", begin);
    return end == std::string::npos ? std::string{} : output.substr(begin, end - begin);
}

/// Spec 008 (TP-304.6, RF-10.3): a pack baked with gpgx plays with Tessera in
/// the Runtime. The pack loads, every HD texture is resident and the composed
/// frame differs from the original. With the gpgx core, the original frames
/// of both providers are byte-identical and the prewarm counts agree. The
/// composed images are not compared byte for byte: two runs of the SAME
/// provider already differ there (time-dependent composition), and the
/// FrameView parity of the crossed play is ayther.integration.
/// parity_bench_cross_pack's job in the Engine.
int cross_pack(const std::string &runtime, const std::string &rom, const std::string &pack,
               const std::string &registry, const std::string &gpgx_core) {
    const auto root = std::filesystem::temp_directory_path() /
                      ("ayther-tessera-cross-" +
                       std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    const auto tessera =
        cross_run(runtime, "--provider tessera", rom, pack, registry, root / "tessera");
    require(tessera.output.find("\"emulator_id\":\"tessera\"") != std::string::npos &&
                tessera.output.find("has_pack=1") != std::string::npos,
            "The gpgx pack is not active in the Tessera session: " + tessera.output);
    const auto counts = prewarm_counts(tessera.output);
    require(!counts.empty() && counts.ends_with(" 0") && !counts.starts_with("0/"),
            "HD textures of the gpgx pack are not all resident with Tessera: " + counts);
    require(!tessera.original.empty() && tessera.composed != tessera.original,
            "The gpgx pack did not change the Tessera presentation");
    if (!gpgx_core.empty()) {
        const auto gpgx =
            cross_run(runtime, "--core " + quote(gpgx_core), rom, pack, registry, root / "gpgx");
        require(gpgx.output.find("\"emulator_id\":\"gpgx\"") != std::string::npos,
                "The reference session is not gpgx");
        require(gpgx.original == tessera.original,
                "The original frame 30 differs between gpgx and Tessera");
        require(prewarm_counts(gpgx.output) == counts,
                "The HD textures resident differ between gpgx and Tessera");
    }
    std::error_code ignored;
    std::filesystem::remove_all(root, ignored);
    std::cout << "Native Runtime gpgx-baked pack with Tessera passed"
              << (gpgx_core.empty() ? " (no gpgx reference)" : " (gpgx reference compared)")
              << '\n';
    return 0;
}

struct NativeRunMetrics {
    std::vector<std::map<std::string, std::string>> frames;
    std::map<std::string, std::string> audio;
};

NativeRunMetrics run_native_case(const std::string &runtime, const std::string &arguments,
                                 const std::filesystem::path &scratch, std::size_t expected_frames,
                                 const std::string &label) {
    int code = -1;
    const auto output = run(runtime, arguments, scratch, code);
    require(code == 0, label + ": Runtime failed: " + output);
    require(output.find("AYTHER_NATIVE_DONE frames=" + std::to_string(expected_frames)) !=
                std::string::npos,
            label + ": did not complete " + std::to_string(expected_frames) + " frames");
    NativeRunMetrics result;
    std::istringstream lines(output);
    std::string line;
    while (std::getline(lines, line)) {
        if (line.starts_with("AYTHER_NATIVE_FRAME "))
            result.frames.push_back(fields(line));
        else if (line.starts_with("AYTHER_NATIVE_AUDIO "))
            result.audio = fields(line);
    }
    require(result.frames.size() == expected_frames,
            label + ": frame count mismatch (" + std::to_string(result.frames.size()) + ")");
    return result;
}

void assert_contract_identities_equal(const NativeRunMetrics &baseline,
                                      const NativeRunMetrics &candidate, const std::string &label,
                                      bool check_pcm) {
    require(baseline.frames.size() == candidate.frames.size(),
            label + ": frame count differs from baseline");
    for (std::size_t i = 0; i < baseline.frames.size(); ++i) {
        require(candidate.frames[i].at("frame") == baseline.frames[i].at("frame") &&
                    candidate.frames[i].at("original") == baseline.frames[i].at("original") &&
                    candidate.frames[i].at("presented") == baseline.frames[i].at("presented"),
                label + ": visual contract identity changed at frame " + std::to_string(i + 1));
        if (check_pcm) {
            require(candidate.frames[i].at("pcm") == baseline.frames[i].at("pcm"),
                    label + ": PCM contract identity changed at frame " + std::to_string(i + 1));
        }
    }
}

/// Spec 008 (TP-701): product-path consolidation for peripherals, 68k overclock,
/// YM2612/YM3438 variants and 3-band output equalizer, verifying contract
/// frame/PCM identity invariance.
int phase7_product(const std::string &runtime, const std::string &fx03_rom,
                   const std::string &fx03_pack, const std::string &fx03_trust,
                   const std::string &fx02_rom) {
    const auto root = std::filesystem::temp_directory_path() /
                      ("ayther-tessera-phase7-" +
                       std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    std::filesystem::create_directories(root);
    _putenv_s("APPDATA", root.string().c_str());

    const std::string fx03_base_args = "--provider tessera --rom " + quote(fx03_rom) +
                                       " --pack " + quote(fx03_pack) + " --trust-registry " +
                                       quote(fx03_trust) + " --frames 30 --native-input-mask 1";
    const auto base = run_native_case(runtime, fx03_base_args, root / "base.txt", 30, "base");

    const std::array<const char *, 6> peripherals{
        "0:six_button", "0:team_player", "1:four_way_play",
        "0:mega_mouse", "1:menacer",     "1:justifier",
    };
    for (const char *p : peripherals) {
        const std::string label = std::string("peripheral ") + p;
        const auto res =
            run_native_case(runtime, fx03_base_args + " --native-peripheral " + p,
                            root / "periph.txt", 30, label);
        assert_contract_identities_equal(base, res, label, true);
    }

    const auto oc100 =
        run_native_case(runtime, fx03_base_args + " --native-overclock 100",
                        root / "overclock100.txt", 30, "overclock 100");
    assert_contract_identities_equal(base, oc100, "overclock 100", true);

    for (const char *oc : {"200", "250"}) {
        const std::string label = std::string("overclock ") + oc;
        const auto run_a =
            run_native_case(runtime, fx03_base_args + " --native-overclock " + oc,
                            root / "overclock_a.txt", 30, label + " a");
        const auto run_b =
            run_native_case(runtime, fx03_base_args + " --native-overclock " + oc,
                            root / "overclock_b.txt", 30, label + " b");
        assert_contract_identities_equal(run_a, run_b, label + " determinism", true);
    }

    for (const char *ym : {"ym2612", "ym3438"}) {
        const std::string label = std::string("ym ") + ym;
        const auto res =
            run_native_case(runtime, fx03_base_args + " --native-ym " + ym,
                            root / "ym.txt", 30, label);
        assert_contract_identities_equal(base, res, label, false);
    }

    const auto eq_fx03 = run_native_case(
        runtime,
        fx03_base_args +
            " --native-audio-device --audio-eq-low -6 --audio-eq-mid 3 --audio-eq-high 6",
        root / "eq_fx03.txt", 30, "eq fx03");
    assert_contract_identities_equal(base, eq_fx03, "eq fx03", true);
    require(!eq_fx03.audio.empty() && std::stoull(eq_fx03.audio.at("device")) > 0 &&
                std::stoull(eq_fx03.audio.at("source_frames")) > 0,
            "eq fx03: audio device metrics missing");

    const std::string fx02_base_args = "--provider tessera --rom " + quote(fx02_rom) +
                                       " --frames 60 --native-input-mask 32 --native-audio-device";
    const auto fx02_base =
        run_native_case(runtime, fx02_base_args, root / "fx02_base.txt", 60, "fx02 base");
    const auto fx02_eq = run_native_case(
        runtime,
        fx02_base_args + " --audio-eq-low -6 --audio-eq-mid 3 --audio-eq-high 6",
        root / "fx02_eq.txt", 60, "fx02 eq");
    assert_contract_identities_equal(fx02_base, fx02_eq, "fx02 eq", true);
    require(!fx02_eq.audio.empty() && std::stoull(fx02_eq.audio.at("device")) > 0 &&
                std::stoull(fx02_eq.audio.at("source_frames")) > 0 &&
                std::stoi(fx02_eq.audio.at("source_peak")) > 16,
            "fx02 eq: active audio device delivery failed");

    for (const char *ym : {"ym2612", "ym3438"}) {
        const std::string label = std::string("fx02 ym ") + ym;
        const auto res =
            run_native_case(runtime, fx02_base_args + " --native-ym " + ym,
                            root / "fx02_ym.txt", 60, label);
        assert_contract_identities_equal(fx02_base, res, label, false);
        require(!res.audio.empty() && std::stoull(res.audio.at("device")) > 0 &&
                    std::stoull(res.audio.at("source_frames")) > 0 &&
                    std::stoi(res.audio.at("source_peak")) > 16,
                label + ": active audio device delivery failed");
    }

    // Full RuntimeApplication product path (Vulkan swapchain + overlay + capture):
    // applying Phase 7 controls + EQ together must preserve the captured original frame.
    const auto full_base = cross_run(runtime, "--provider tessera", fx03_rom, fx03_pack,
                                     fx03_trust, root / "full_base");
    const auto full_phase7 = cross_run(
        runtime,
        "--provider tessera --native-peripheral 0:team_player --native-overclock 100 "
        "--native-ym ym3438 --audio-eq-low -6 --audio-eq-mid 3 --audio-eq-high 6",
        fx03_rom, fx03_pack, fx03_trust, root / "full_phase7");
    require(!full_base.original.empty() && full_base.original == full_phase7.original,
            "Full RuntimeApplication path original capture changed with Phase 7 options");

    std::error_code ignored;
    std::filesystem::remove_all(root, ignored);
    std::cout << "Native Runtime Phase 7 product consolidation (peripherals, overclock, YM, EQ) "
                 "passed\n";
    return 0;
}

} // namespace

int main(int argc, char **argv) {
    if (argc == 6 && std::string(argv[1]) == "--phase7-product") {
        try {
            return phase7_product(argv[2], argv[3], argv[4], argv[5],
                                  (std::filesystem::path(argv[3]).parent_path().parent_path() /
                                   "fx02" / "program.md")
                                      .string());
        } catch (const std::exception &error) {
            std::cerr << error.what() << '\n';
            return 1;
        }
    }
    if ((argc == 6 || argc == 7) && std::string(argv[1]) == "--cross-pack") {
        try {
            return cross_pack(argv[2], argv[3], argv[4], argv[5], argc == 7 ? argv[6] : "");
        } catch (const std::exception &error) {
            std::cerr << error.what() << '\n';
            return 1;
        }
    }
    if (argc == 4 && std::string(argv[1]) == "--present") {
        try {
            return present_variants(argv[2], argv[3]);
        } catch (const std::exception &error) {
            std::cerr << error.what() << '\n';
            return 1;
        }
    }
    if (argc == 4 && std::string(argv[1]) == "--active-audio") {
        try {
            const auto scratch =
                std::filesystem::temp_directory_path() /
                ("ayther-native-audio-" +
                 std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) +
                 ".txt");
            int code = -1;
            const auto output =
                run(argv[2],
                    "--provider tessera --rom " + quote(argv[3]) +
                        " --frames 180 --native-input-mask 32 --native-audio-device",
                    scratch, code);
            require(code == 0 && output.find("AYTHER_NATIVE_DONE frames=180") != std::string::npos,
                    "Active audio Runtime process failed");
            std::istringstream lines(output);
            std::string line;
            std::map<std::string, std::string> metrics;
            while (std::getline(lines, line))
                if (line.starts_with("AYTHER_NATIVE_AUDIO "))
                    metrics = fields(line);
            require(!metrics.empty() && std::stoull(metrics.at("source_frames")) > 100000 &&
                        std::stoull(metrics.at("active_samples")) > 1000 &&
                        std::stoi(metrics.at("source_peak")) > 16,
                    "FX-02 active PCM was not delivered to the audio device");
            std::error_code ignored;
            std::filesystem::remove(scratch, ignored);
            std::cout << "Native Runtime FX-02 active device audio passed\n";
            return 0;
        } catch (const std::exception &error) {
            std::cerr << error.what() << '\n';
            return 1;
        }
    }
    if (argc != 5 && argc != 6)
        return 2;
    try {
        const std::string runtime = argv[1];
        const std::string rom = argv[2];
        const std::string pack = argv[3];
        const std::string trust = argv[4];
        const bool device_test = argc == 6 && std::string(argv[5]) == "--device";
        const auto scratch =
            std::filesystem::temp_directory_path() /
            ("ayther-native-runtime-" +
             std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) + ".txt");
        int code = -1;
        const auto arguments = "--provider tessera --rom " + quote(rom) + " --pack " + quote(pack) +
                               " --trust-registry " + quote(trust) +
                               " --frames 4 --native-input-mask 1";
        // Tessera v0.2 (megadrive backend) has no observation-mask presentation
        // policy: the pack never confirms, every frame presents the original and
        // the presentation controls of the v0.1 MVP are refused (spec 008).
        const auto output = run(runtime, arguments, scratch, code);
        require(code == 0, "Native Runtime process failed: " + output);
        std::vector<std::map<std::string, std::string>> frames;
        std::map<std::string, std::string> flow, events;
        std::istringstream lines(output);
        std::string line;
        while (std::getline(lines, line)) {
            if (line.starts_with("AYTHER_NATIVE_FRAME "))
                frames.push_back(fields(line));
            if (line.starts_with("AYTHER_NATIVE_FLOW "))
                flow = fields(line);
            if (line.starts_with("AYTHER_NATIVE_EVENTS "))
                events = fields(line);
        }
        require(frames.size() == 4 &&
                    output.find("AYTHER_NATIVE_DONE frames=4") != std::string::npos,
                "Native Runtime did not advance exactly four frames");
        require(output.find("sin política de presentación") != std::string::npos,
                "The megadrive backend was expected to lack the presentation policy");
        require(!flow.empty() && flow.at("frames") == "4" && flow.at("composed_frames") == "0" &&
                    flow.at("fallback_frames") == "4" && flow.at("fallback_policy") == "4" &&
                    flow.at("composed_copy") == "0" && !events.empty() &&
                    events.at("supported") == "0",
                "Native metric counts disagree with the v0.2 original-only presentation");
        for (std::size_t index = 0; index < frames.size(); ++index) {
            require(frames[index].at("frame") == std::to_string(index + 1),
                    "Frame identity is not consecutive");
            require(frames[index].at("presented") == frames[index].at("original"),
                    "A frame presented something other than the original");
            require(!frames[index].at("pcm").empty(), "Original PCM identity is missing");
            require(frames[index].at("transaction") == "0" && frames[index].at("flags") == "0",
                    "A control transaction was confirmed without a policy");
        }
        const auto controls =
            run(runtime,
                "--provider tessera --rom " + quote(rom) + " --pack " + quote(pack) +
                    " --trust-registry " + quote(trust) +
                    " --frames 4 --native-deactivate-at 2 --native-reactivate-at 4",
                scratch, code);
        require(code != 0 &&
                    controls.find("no admite controles de presentación") != std::string::npos,
                "Presentation controls were not refused explicitly: " + controls);
        const auto invalid = run(
            runtime, "--provider tessera --core forbidden.dll --rom " + quote(rom) + " --frames 1",
            scratch, code);
        require(code == 64 && invalid.find("args.provider_conflict") != std::string::npos,
                "Native provider accepted a libretro core");
        const auto invalid_mask =
            run(runtime,
                "--provider tessera --rom " + quote(rom) + " --frames 1 --native-input-mask 256",
                scratch, code);
        require(code != 0 && invalid_mask.find("AYTHER_NATIVE_FRAME ") == std::string::npos,
                "Invalid full-state input advanced the native session");
        const auto invalid_order =
            run(runtime,
                "--provider tessera --rom " + quote(rom) + " --frames 4 --native-deactivate-at 4 " +
                    "--native-reactivate-at 2",
                scratch, code);
        require(code != 0 && invalid_order.find("AYTHER_NATIVE_FRAME ") == std::string::npos,
                "Out-of-order presentation control advanced the native session");
        const auto missing_pack =
            run(runtime,
                "--provider tessera --rom " + quote(rom) + " --pack " + quote(pack + ".missing") +
                    " --trust-registry " + quote(trust) + " --frames 1",
                scratch, code);
        require(code != 0 && missing_pack.find("AYTHER_NATIVE_FRAME ") == std::string::npos,
                "Missing graphics pack advanced the native session");
        if (device_test) {
            const auto probe_output =
                run(runtime, arguments + " --native-visible --native-gpu-probe", scratch, code);
            require(code == 0, "Vulkan readback failed: " + probe_output);
            std::vector<std::map<std::string, std::string>> gpu_frames;
            std::vector<std::map<std::string, std::string>> probe_native_frames;
            std::istringstream probe_lines(probe_output);
            while (std::getline(probe_lines, line)) {
                if (line.starts_with("AYTHER_NATIVE_GPU_FRAME "))
                    gpu_frames.push_back(fields(line));
                if (line.starts_with("AYTHER_NATIVE_FRAME "))
                    probe_native_frames.push_back(fields(line));
            }
            require(probe_native_frames.size() == frames.size(),
                    "GPU path changed the number of native frames");
            for (std::size_t index = 0; index < frames.size(); ++index) {
                require(probe_native_frames[index].at("original") == frames[index].at("original") &&
                            probe_native_frames[index].at("pcm") == frames[index].at("pcm") &&
                            probe_native_frames[index].at("presented") ==
                                frames[index].at("presented"),
                        "GPU path changed original video, audio, or composition");
            }
            require(gpu_frames.size() == 4, "GPU path did not read back four frames");
            for (const auto &gpu_frame : gpu_frames)
                require(gpu_frame.at("magenta_pixels") == "0",
                        "GPU pixels show the pack although v0.2 presents the original");
            const auto device_output =
                run(runtime,
                    "--provider tessera --rom " + quote(rom) + " --pack " + quote(pack) +
                        " --trust-registry " + quote(trust) +
                        " --frames 90 --native-visible --native-audio-device",
                    scratch, code);
            require(code == 0, "Vulkan/audio Runtime process failed: " + device_output);
            std::map<std::string, std::string> presentation, audio, gpu_timestamp;
            std::map<std::string, std::map<std::string, std::string>> costs;
            std::istringstream device_lines(device_output);
            while (std::getline(device_lines, line)) {
                if (line.starts_with("AYTHER_NATIVE_PRESENT "))
                    presentation = fields(line);
                if (line.starts_with("AYTHER_NATIVE_AUDIO "))
                    audio = fields(line);
                if (line.starts_with("AYTHER_NATIVE_GPU_TIMESTAMP "))
                    gpu_timestamp = fields(line);
                if (line.starts_with("AYTHER_NATIVE_COST ")) {
                    auto item = fields(line);
                    costs.emplace(item.at("stage"), std::move(item));
                }
            }
            require(!presentation.empty() && !audio.empty(),
                    "GPU or audio device metrics are absent");
            require(!gpu_timestamp.empty() && gpu_timestamp.at("supported") == "1" &&
                        gpu_timestamp.at("samples") == "90" &&
                        gpu_timestamp.at("scope") == "top_image_ready_bottom" &&
                        std::stoul(gpu_timestamp.at("valid_bits")) > 0 &&
                        std::stod(gpu_timestamp.at("period_ns")) > 0 &&
                        costs.contains("gpu_execute") && costs.contains("gpu_image_wait") &&
                        costs.contains("gpu_command_span") &&
                        costs.at("gpu_execute").at("count") == "60" &&
                        costs.at("gpu_image_wait").at("count") == "60" &&
                        costs.at("gpu_command_span").at("count") == "60" &&
                        std::stod(costs.at("gpu_execute").at("p50")) > 0,
                    "GPU execution timestamps are incomplete");
            require(presentation.at("frames") == "90" && presentation.at("intervals") == "89" &&
                        presentation.at("validation_errors") == "0" &&
                        presentation.at("effective_timestamps") == "unavailable",
                    "GPU presentation delivery coverage is incomplete");
            const auto p50 = std::stod(presentation.at("p50_ms"));
            const auto p95 = std::stod(presentation.at("p95_ms"));
            const auto p99 = std::stod(presentation.at("p99_ms"));
            const auto maximum = std::stod(presentation.at("max_ms"));
            require(p50 > 0 && p50 <= p95 && p95 <= p99 && p99 <= maximum,
                    "Presentation intervals are not valid monotonic percentiles");
            require(std::stoull(audio.at("device")) > 0 &&
                        std::stoull(audio.at("source_frames")) > 0 &&
                        std::stoull(audio.at("callback_calls")) > 0 && audio.contains("episodes") &&
                        audio.contains("missing_samples") && audio.contains("total_ms") &&
                        audio.contains("max_ms"),
                    "Audio device or underrun coverage is incomplete");
            for (const char *stage :
                 {"engine_step", "engine_frame", "runtime_hash", "runtime_device"}) {
                require(costs.contains(stage) && costs.at(stage).at("unit") == "us" &&
                            costs.at(stage).at("warmup") == "30" &&
                            costs.at(stage).at("count") == "60" &&
                            std::stod(costs.at(stage).at("p50")) > 0,
                        "Runtime stage cost is incomplete");
            }
        }
        std::error_code ignored;
        std::filesystem::remove(scratch, ignored);
        std::cout
            << "Native Runtime FX-03 original presentation, PCM and refused controls passed\n";
        return 0;
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
