#include "provider_probe.h"

#include "json_fields.h"

#include <charconv>
#include <vector>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#else
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

namespace ayther::minos {
namespace {

constexpr std::string_view marker = "AYTHER_QA_PROVIDER_PROBE ";

std::vector<std::string> collect_string_array(const JsonFields &fields, std::string_view prefix) {
    std::vector<std::string> out;
    for (const auto &f : fields.fields()) {
        if (f.kind == JsonKind::string && f.path.starts_with(prefix) &&
            f.path.size() > prefix.size() && f.path[prefix.size()] == '[') {
            out.push_back(f.text);
        }
    }
    return out;
}

} // namespace

std::optional<ProviderProbe> parse_provider_probe_output(const std::string_view stdout_text) {
    const auto pos = stdout_text.find(marker);
    if (pos == std::string_view::npos) {
        return std::nullopt;
    }
    std::string_view rest = stdout_text.substr(pos + marker.size());
    if (const auto nl = rest.find('\n'); nl != std::string_view::npos) {
        rest = rest.substr(0, nl);
    }
    if (!rest.empty() && rest.back() == '\r') {
        rest.remove_suffix(1);
    }
    const auto parsed = parse_json_fields(rest);
    if (!parsed) {
        return std::nullopt;
    }
    const auto &fields = *parsed;
    ProviderProbe probe;
    probe.ok = fields.boolean("ok").value_or(false);
    probe.error_code = std::string(fields.string("error_code").value_or(""));
    probe.provider = std::string(fields.string("provider").value_or(""));
    probe.family = std::string(fields.string("family").value_or(""));
    probe.declared_version = std::string(fields.string("declared_version").value_or(""));
    probe.binary_digest = std::string(fields.string("binary_digest").value_or(""));
    probe.config_digest = std::string(fields.string("config_digest").value_or(""));
    if (const auto bid = fields.string("backend_id")) {
        probe.backend_id = std::string(*bid);
    }
    if (const auto tcd = fields.string("tessera_content_digest")) {
        probe.tessera_content_digest = std::string(*tcd);
    }
    probe.systems_supported = collect_string_array(fields, "systems_supported");
    probe.rom_system = std::string(fields.string("rom_system").value_or(""));
    probe.video_region = std::string(fields.string("video_region").value_or("unknown"));
    if (const auto *fps_field = fields.find("timing_fps");
        fps_field != nullptr && fps_field->kind == JsonKind::number) {
        double fps = 0.0;
        std::from_chars(fps_field->text.data(), fps_field->text.data() + fps_field->text.size(),
                        fps);
        probe.timing_fps = fps;
    }
    probe.pack_supported = fields.boolean("pack_supported").value_or(true);
    if (const auto pr = fields.string("pack_reason")) {
        probe.pack_reason = std::string(*pr);
    }
    probe.deterministic_axes = collect_string_array(fields, "deterministic_axes");
    probe.available_axes = collect_string_array(fields, "available_axes");
    return probe;
}

std::optional<ProviderProbe> run_provider_probe_subprocess(const std::filesystem::path &runtime_exe,
                                                           const std::string_view provider,
                                                           const std::filesystem::path &rom_path,
                                                           const std::filesystem::path &core_path,
                                                           const std::filesystem::path &pack_path) {
    if (runtime_exe.empty()) {
        return std::nullopt;
    }
#ifdef _WIN32
    SECURITY_ATTRIBUTES sa{};
    sa.nLength = sizeof(sa);
    sa.bInheritHandle = TRUE;
    HANDLE out_read = nullptr;
    HANDLE out_write = nullptr;
    if (!CreatePipe(&out_read, &out_write, &sa, 0)) {
        return std::nullopt;
    }
    SetHandleInformation(out_read, HANDLE_FLAG_INHERIT, 0);

    STARTUPINFOW si{};
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdOutput = out_write;
    si.hStdError = out_write;
    si.hStdInput = GetStdHandle(STD_INPUT_HANDLE);

    std::wstring cmd = L"\"" + runtime_exe.wstring() + L"\" --qa-probe-provider --provider " +
                       std::wstring(provider.begin(), provider.end()) + L" --rom \"" +
                       rom_path.wstring() + L"\"";
    if (!core_path.empty() && provider != "tessera") {
        cmd += L" --core \"" + core_path.wstring() + L"\"";
    }
    if (!pack_path.empty()) {
        cmd += L" --pack \"" + pack_path.wstring() + L"\"";
    }

    PROCESS_INFORMATION pi{};
    const BOOL ok = CreateProcessW(nullptr, cmd.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW,
                                   nullptr, nullptr, &si, &pi);
    CloseHandle(out_write);
    if (!ok) {
        CloseHandle(out_read);
        return std::nullopt;
    }
    std::string stdout_text;
    char buf[4096];
    DWORD n = 0;
    while (ReadFile(out_read, buf, sizeof(buf), &n, nullptr) && n > 0) {
        stdout_text.append(buf, n);
    }
    CloseHandle(out_read);
    WaitForSingleObject(pi.hProcess, 10000);
    CloseHandle(pi.hProcess);
    CloseHandle(pi.hThread);
    return parse_provider_probe_output(stdout_text);
#else
    (void)provider;
    (void)rom_path;
    (void)core_path;
    (void)pack_path;
    return std::nullopt;
#endif
}

std::vector<FieldIssue> validate_provider_probe(const ProviderProbe &probe, const bool has_pack) {
    std::vector<FieldIssue> issues;
    if (!probe.ok && probe.error_code == "provider_system_unsupported") {
        issues.push_back({"--rom", "provider_system_unsupported"});
        return issues;
    }
    if (!probe.ok && probe.error_code == "provider_timing_unavailable") {
        issues.push_back({"--runtime", "provider_timing_unavailable"});
        return issues;
    }
    if (probe.timing_fps <= 0.0) {
        issues.push_back({"--runtime", "provider_timing_unavailable"});
        return issues;
    }
    if (!probe.rom_system.empty() && probe.rom_system != "unknown" &&
        !probe.systems_supported.empty()) {
        const auto matches = [&probe](std::string_view sys) {
            if (sys == probe.rom_system) {
                return true;
            }
            if ((sys == "sms" && probe.rom_system == "mastersystem") ||
                (sys == "mastersystem" && probe.rom_system == "sms")) {
                return true;
            }
            return false;
        };
        bool supported = false;
        for (const auto &s : probe.systems_supported) {
            if (matches(s)) {
                supported = true;
                break;
            }
        }
        if (!supported) {
            issues.push_back({"--rom", "provider_system_unsupported"});
        }
    }
    if (has_pack && !probe.pack_supported) {
        issues.push_back({"--pack", "pack_unsupported_for_provider"});
    }
    return issues;
}

ExecutionIdentity build_execution_identity(const ProviderProbe &probe,
                                           const std::string_view runtime_digest,
                                           const std::string_view runtime_version) {
    ExecutionIdentity id;
    id.core.provider = probe.provider.empty() ? "libretro" : probe.provider;
    id.core.family = probe.family;
    id.core.declared_version = probe.declared_version;
    id.core.binary_digest = probe.binary_digest;
    id.core.config_digest = probe.config_digest;
    if (id.core.provider == "tessera") {
        id.core.backend_id = probe.backend_id;
    }
    id.runtime_digest = std::string(runtime_digest);
    id.runtime_version = std::string(runtime_version);
    return id;
}

} // namespace ayther::minos
