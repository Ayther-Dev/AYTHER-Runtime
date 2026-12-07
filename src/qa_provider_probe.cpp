#include "qa_provider_probe.h"

#include "native_session_config.h"

#include <ayther/ayther_session.h>
#include <ayther/engine/core_probe.hpp>
#include <ayther/engine/native_emulation.hpp>

#include <algorithm>
#include <array>
#include <cctype>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iterator>
#include <sstream>

namespace ayther::runtime {
namespace {

std::string hex_bytes(std::span<const std::uint8_t> bytes) {
    static constexpr char digits[] = "0123456789abcdef";
    std::string out;
    out.reserve(bytes.size() * 2U);
    for (const std::uint8_t b : bytes) {
        out.push_back(digits[b >> 4U]);
        out.push_back(digits[b & 0x0fU]);
    }
    return out;
}

std::string sha256_bytes_hex(std::span<const std::uint8_t> bytes) {
    std::array<char, 65> buf{};
    if (ayther_sha256_hex(bytes.data(), bytes.size(), buf.data())) {
        return std::string(buf.data());
    }
    return {};
}

std::string sha256_string_hex(std::string_view text) {
    return sha256_bytes_hex(std::span<const std::uint8_t>(
        reinterpret_cast<const std::uint8_t *>(text.data()), text.size()));
}

std::string sha256_file_hex(const std::filesystem::path &path) {
    std::ifstream file(path, std::ios::binary);
    if (!file) {
        return {};
    }
    std::vector<std::uint8_t> bytes(std::istreambuf_iterator<char>(file),
                                    std::istreambuf_iterator<char>{});
    return sha256_bytes_hex(bytes);
}

std::string json_quote(std::string_view text) {
    std::string out = "\"";
    for (const unsigned char ch : text) {
        switch (ch) {
        case '"':
            out += "\\\"";
            break;
        case '\\':
            out += "\\\\";
            break;
        case '\n':
            out += "\\n";
            break;
        case '\r':
            out += "\\r";
            break;
        case '\t':
            out += "\\t";
            break;
        default:
            if (ch < 0x20U) {
                char buf[7];
                std::snprintf(buf, sizeof(buf), "\\u%04x", ch);
                out += buf;
            } else {
                out.push_back(static_cast<char>(ch));
            }
            break;
        }
    }
    out.push_back('"');
    return out;
}

std::string json_string_array(const std::vector<std::string> &items) {
    std::string out = "[";
    for (std::size_t i = 0; i < items.size(); ++i) {
        if (i != 0U) {
            out.push_back(',');
        }
        out += json_quote(items[i]);
    }
    out.push_back(']');
    return out;
}

std::string to_lower_ascii(std::string_view sv) {
    std::string out;
    out.reserve(sv.size());
    for (const char c : sv) {
        out.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(c))));
    }
    return out;
}

std::string infer_rom_system_from_ext(const std::filesystem::path &rom_path) {
    auto ext = to_lower_ascii(rom_path.extension().string());
    if (!ext.empty() && ext.front() == '.') {
        ext.erase(ext.begin());
    }
    if (ext == "md" || ext == "gen" || ext == "bin" || ext == "smd" || ext == "rom")
        return "megadrive";
    if (ext == "sms")
        return "sms";
    if (ext == "gg")
        return "gamegear";
    if (ext == "sg")
        return "sg1000";
    if (ext == "aytest")
        return "synthetic";
    return "unknown";
}

std::string resolve_libretro_family(std::string_view library_name) {
    if (library_name == "Genesis Plus GX") {
        return "gpgx";
    }
    if (library_name.find("Synthetic") != std::string_view::npos ||
        library_name.find("synthetic") != std::string_view::npos) {
        return "synthetic";
    }
    return "unlisted";
}

void append_unique(std::vector<std::string> &vec, std::string value) {
    if (std::find(vec.begin(), vec.end(), value) == vec.end()) {
        vec.push_back(std::move(value));
    }
}

std::vector<std::string> systems_from_extensions(std::string_view valid_extensions) {
    std::vector<std::string> systems;
    std::size_t pos = 0;
    while (pos < valid_extensions.size()) {
        const auto sep = valid_extensions.find('|', pos);
        const auto ext =
            to_lower_ascii(sep == std::string_view::npos ? valid_extensions.substr(pos)
                                                         : valid_extensions.substr(pos, sep - pos));
        if (ext == "md" || ext == "gen" || ext == "bin" || ext == "smd")
            append_unique(systems, "megadrive");
        else if (ext == "sms")
            append_unique(systems, "sms");
        else if (ext == "gg")
            append_unique(systems, "gamegear");
        else if (ext == "sg")
            append_unique(systems, "sg1000");
        else if (ext == "aytest")
            append_unique(systems, "synthetic");
        if (sep == std::string_view::npos) {
            break;
        }
        pos = sep + 1;
    }
    return systems;
}

std::string tessera_system_name(std::uint32_t system_id) {
    switch (system_id) {
    case 1:
        return "megadrive";
    case 2:
        return "mastersystem";
    case 3:
        return "gamegear";
    case 4:
        return "sg1000";
    default:
        return "unknown";
    }
}

std::string detect_video_region(const ayther::AytherSession &session, double fps) {
    const auto info = session.system_info();
    if (info.ok) {
        if (fps > 0.0 && fps <= 52.0) {
            return "pal";
        }
        if (fps > 52.0) {
            return "ntsc";
        }
    }
    return "unknown";
}

std::vector<std::string> axes_for_provider(std::string_view provider, std::string_view family) {
    if (provider == "tessera" || family == "gpgx") {
        return {"inputs", "hd", "audio", "video", "game_state"};
    }
    return {"inputs", "hd", "audio"};
}

void evaluate_pack_support(const RuntimeOptions &options, const ayther::AytherSession &session,
                           ProviderProbeReport &report) {
    if (options.pack_path.empty()) {
        report.pack_supported = true;
        report.pack_reason.reset();
        return;
    }
    if (!session.has_pack()) {
        report.pack_supported = false;
        report.pack_reason = "pack_unsupported_for_provider";
    } else {
        report.pack_supported = true;
        report.pack_reason.reset();
    }
}

} // namespace

ProviderProbeReport probe_provider(const RuntimeOptions &options) {
    ProviderProbeReport report;
    report.provider = options.provider.empty() ? "libretro" : options.provider;
    report.rom_system = infer_rom_system_from_ext(options.rom_path);

    if (report.provider == "tessera") {
        report.family = "tessera";
        std::vector<ayther::engine::NativeBackendInfo> backends;
        if (ayther::engine::NativeEmulation::backends(backends).code != 0 || backends.empty()) {
            report.error_code = "provider_unavailable";
            return report;
        }
        for (const auto &b : backends) {
            append_unique(report.systems_supported, b.id);
        }

        std::vector<std::uint8_t> rom_bytes;
        {
            std::ifstream rom_file(options.rom_path, std::ios::binary);
            rom_bytes.assign(std::istreambuf_iterator<char>{rom_file},
                             std::istreambuf_iterator<char>{});
        }
        const auto sys_override = infer_native_system_override(options.rom_path);
        ayther::engine::NativeDetection detection;
        if (ayther::engine::NativeEmulation::detect(rom_bytes, sys_override, detection).code != 0) {
            report.error_code = "provider_system_unsupported";
            return report;
        }
        report.rom_system = tessera_system_name(detection.system);
        report.tessera_content_digest = hex_bytes(detection.content_sha256);

        auto prepared = megadrive_session_config(std::move(rom_bytes), {}, sys_override);
        if (!prepared.ok) {
            report.error_code = prepared.reason == "core.unsupported_system"
                                    ? "provider_system_unsupported"
                                    : "provider_unavailable";
            return report;
        }
        report.backend_id = prepared.config.backend_id;
        for (const auto &b : backends) {
            if (b.id == *report.backend_id) {
                report.declared_version = b.version;
                report.binary_digest = hex_bytes(b.build_id);
                break;
            }
        }
        report.config_digest = sha256_bytes_hex(prepared.config.config);

        ayther::AytherSession::Config scfg;
        scfg.provider = ayther::EmulationProvider::tessera_native;
        scfg.native_config = std::move(prepared.config);
        scfg.pack_path = options.pack_path;
        scfg.trust_registry = options.trust_registry_path;
        scfg.enable_audio = false;
        scfg.derive_core_pack = false;
        auto created = ayther::AytherSession::create(scfg);
        if (!created) {
            report.error_code = "provider_timing_unavailable";
            return report;
        }
        report.timing_fps = (*created)->timing_fps();
        if (report.timing_fps <= 0.0) {
            // Tessera populates effective timing after advancing one probe frame in the isolated
            // probe session (MD-006 / D-12: probe frame stays outside audited replay).
            (void)(*created)->step();
            report.timing_fps = (*created)->timing_fps();
        }
        if (report.timing_fps <= 0.0) {
            report.error_code = "provider_timing_unavailable";
            return report;
        }
        report.video_region = detect_video_region(**created, report.timing_fps);
        evaluate_pack_support(options, **created, report);
        report.deterministic_axes = axes_for_provider(report.provider, report.family);
        report.available_axes = axes_for_provider(report.provider, report.family);
        report.ok = true;
        return report;
    }

    // Libretro provider
    const auto core_report = ayther::engine::probe_core_v2(options.core_path);
    if (!core_report.loaded) {
        report.error_code = "core_load_failed";
        return report;
    }
    report.binary_digest = sha256_file_hex(options.core_path);
    if (auto probed = ayther::engine::probe_core(options.core_path)) {
        const auto &info = probed->info();
        report.family = resolve_libretro_family(info.library_name);
        report.declared_version = info.library_version;
        report.systems_supported = systems_from_extensions(info.valid_extensions);
    } else {
        report.family = "unlisted";
    }

    std::string cfg_canonical = "provider=libretro\n";
    for (const auto &opt : options.core_options) {
        cfg_canonical += "core_option=" + opt.first + "=" + opt.second + "\n";
    }
    if (!options.patch_path.empty()) {
        cfg_canonical += "patch=" + sha256_file_hex(options.patch_path) + "\n";
    }
    report.config_digest = sha256_string_hex(cfg_canonical);

    ayther::AytherSession::Config scfg;
    scfg.core_path = options.core_path;
    scfg.rom_path = options.rom_path;
    scfg.pack_path = options.pack_path;
    scfg.trust_registry = options.trust_registry_path;
    scfg.enable_audio = false;
    scfg.derive_core_pack = false;
    scfg.core_options = options.core_options;
    scfg.patch_path = options.patch_path;
    auto created = ayther::AytherSession::create(scfg);
    if (!created) {
        report.error_code = "provider_timing_unavailable";
        return report;
    }
    report.timing_fps = (*created)->timing_fps();
    if (report.timing_fps <= 0.0) {
        report.error_code = "provider_timing_unavailable";
        return report;
    }
    report.video_region = detect_video_region(**created, report.timing_fps);
    evaluate_pack_support(options, **created, report);
    report.deterministic_axes = axes_for_provider(report.provider, report.family);
    report.available_axes = axes_for_provider(report.provider, report.family);
    report.ok = true;
    return report;
}

std::string format_provider_probe_json(const ProviderProbeReport &report) {
    std::ostringstream out;
    out << "{\"ok\":" << (report.ok ? "true" : "false");
    if (!report.error_code.empty()) {
        out << ",\"error_code\":" << json_quote(report.error_code);
    }
    out << ",\"provider\":" << json_quote(report.provider)
        << ",\"family\":" << json_quote(report.family)
        << ",\"declared_version\":" << json_quote(report.declared_version)
        << ",\"binary_digest\":" << json_quote(report.binary_digest)
        << ",\"config_digest\":" << json_quote(report.config_digest);
    if (report.backend_id) {
        out << ",\"backend_id\":" << json_quote(*report.backend_id);
    }
    if (report.tessera_content_digest) {
        out << ",\"tessera_content_digest\":" << json_quote(*report.tessera_content_digest);
    }
    out << ",\"systems_supported\":" << json_string_array(report.systems_supported)
        << ",\"rom_system\":" << json_quote(report.rom_system)
        << ",\"video_region\":" << json_quote(report.video_region)
        << ",\"timing_fps\":" << std::fixed << std::setprecision(6) << report.timing_fps
        << ",\"pack_supported\":" << (report.pack_supported ? "true" : "false");
    if (report.pack_reason) {
        out << ",\"pack_reason\":" << json_quote(*report.pack_reason);
    }
    out << ",\"deterministic_axes\":" << json_string_array(report.deterministic_axes)
        << ",\"available_axes\":" << json_string_array(report.available_axes) << "}";
    return out.str();
}

int run_qa_provider_probe(const RuntimeOptions &options) noexcept {
    try {
        const auto report = probe_provider(options);
        const std::string json = format_provider_probe_json(report);
        std::fprintf(stdout, "AYTHER_QA_PROVIDER_PROBE %s\n", json.c_str());
        std::fflush(stdout);
        return report.ok ? 0 : 1;
    } catch (...) {
        std::fprintf(stdout, "AYTHER_QA_PROVIDER_PROBE "
                             "{\"ok\":false,\"error_code\":\"provider_probe_exception\"}\n");
        std::fflush(stdout);
        return 1;
    }
}

std::vector<std::string> axes_for_provider(std::string_view provider, std::string_view family) {
    if (provider == "tessera" || family == "gpgx") {
        return {"inputs", "hd", "audio", "video", "game_state"};
    }
    return {"inputs", "hd", "audio"};
}

void evaluate_pack_support(const RuntimeOptions &options, const ayther::AytherSession &session,
                           ProviderProbeReport &report) {
    if (options.pack_path.empty()) {
        report.pack_supported = true;
        report.pack_reason.reset();
        return;
    }
    if (!session.has_pack()) {
        report.pack_supported = false;
        report.pack_reason = "pack_unsupported_for_provider";
    } else {
        report.pack_supported = true;
        report.pack_reason.reset();
    }
}

} // namespace ayther::runtime
