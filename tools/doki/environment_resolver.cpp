#include "environment_resolver.h"

#include <toml++/toml.hpp>

#include <cctype>
#include <fstream>
#include <iterator>
#include <system_error>

namespace ayther::doki {
namespace {

constexpr std::uintmax_t max_play_config_bytes = 1024U * 1024U;

std::optional<std::string_view> play_ce_platform_for_extension(std::string_view ext) noexcept {
    std::string lowered;
    lowered.reserve(ext.size());
    for (const char ch : ext) {
        lowered.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(ch))));
    }
    if (lowered == "md" || lowered == "gen" || lowered == "bin" || lowered == "rom")
        return "Mega Drive";
    if (lowered == "smc" || lowered == "sfc" || lowered == "fig")
        return "SNES";
    if (lowered == "nes" || lowered == "unf")
        return "NES";
    if (lowered == "gba")
        return "GBA";
    if (lowered == "n64" || lowered == "z64" || lowered == "v64")
        return "N64";
    if (lowered == "gb")
        return "Game Boy";
    if (lowered == "gbc")
        return "GBC";
    if (lowered == "pce")
        return "PC Engine";
    if (lowered == "sms" || lowered == "gg")
        return "Master System";
    return std::nullopt;
}

std::optional<std::string> read_play_config_core(const std::filesystem::path &config,
                                                 std::string_view rom_path) noexcept {
    try {
        std::error_code error;
        if (!std::filesystem::is_regular_file(config, error) ||
            std::filesystem::file_size(config, error) > max_play_config_bytes || error) {
            return std::nullopt;
        }
        std::ifstream input{config, std::ios::binary};
        const std::string text{std::istreambuf_iterator<char>{input},
                               std::istreambuf_iterator<char>{}};
        const auto table = toml::parse(text);
        auto extension = std::filesystem::path{rom_path}.extension().string();
        if (!extension.empty() && extension.front() == '.') {
            extension.erase(extension.begin());
        }
        if (const auto platform = play_ce_platform_for_extension(extension)) {
            if (const auto *cores = table["cores"].as_table()) {
                if (const auto core = (*cores)[*platform].value<std::string>();
                    core && !core->empty()) {
                    return *core;
                }
            }
        }
        if (const auto core = table["default_core"].value<std::string>(); core && !core->empty()) {
            return *core;
        }
        return std::nullopt;
    } catch (...) {
        return std::nullopt;
    }
}

} // namespace

std::string_view runtime_executable_name() noexcept {
#ifdef _WIN32
    return "ayther_runtime.exe";
#else
    return "ayther_runtime";
#endif
}

std::optional<std::filesystem::path> default_play_config_path() {
#ifdef _WIN32
    char *raw{};
    std::size_t size{};
    if (_dupenv_s(&raw, &size, "APPDATA") != 0 || raw == nullptr || size <= 1U) {
        std::free(raw);
        return std::nullopt;
    }
    const std::unique_ptr<char, decltype(&std::free)> value{raw, &std::free};
    return std::filesystem::path{value.get()} / "Ayther" / "play_config.toml";
#elif defined(__APPLE__)
    const auto *const home = std::getenv("HOME");
    if (home == nullptr || home[0] == '\0')
        return std::nullopt;
    return std::filesystem::path{home} / "Library" / "Application Support" / "Ayther" /
           "play_config.toml";
#else
    const auto *const home = std::getenv("HOME");
    if (home == nullptr || home[0] == '\0')
        return std::nullopt;
    return std::filesystem::path{home} / ".config" / "Ayther" / "play_config.toml";
#endif
}

EnvironmentValues resolve_environment(const std::filesystem::path &launcher_directory,
                                      const std::filesystem::path &play_config,
                                      std::string_view rom) {
    EnvironmentValues values;
    const auto runtime = launcher_directory / runtime_executable_name();
    std::error_code error;
    if (std::filesystem::is_regular_file(runtime, error) && !error)
        values.runtime = runtime.string();
    if (!rom.empty())
        values.core = read_play_config_core(play_config, rom);
    return values;
}

} // namespace ayther::doki
