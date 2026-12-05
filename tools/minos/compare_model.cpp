#include "compare_model.h"

#include "content_hash.h"

#include <algorithm>
#include <array>

namespace ayther::minos {
namespace {

void hash_len_str(ContentHasher &hasher, std::string_view s) noexcept {
    const auto len = static_cast<std::uint32_t>(s.size());
    const std::array<std::uint8_t, 4> len_le{
        static_cast<std::uint8_t>(len & 0xffU),
        static_cast<std::uint8_t>((len >> 8U) & 0xffU),
        static_cast<std::uint8_t>((len >> 16U) & 0xffU),
        static_cast<std::uint8_t>((len >> 24U) & 0xffU),
    };
    hasher.update(std::as_bytes(std::span{len_le}));
    hasher.update(std::as_bytes(std::span{s}));
}

[[nodiscard]] std::string hex_sha256(const std::array<std::uint8_t, 32> &bytes) {
    static constexpr std::string_view digits = "0123456789abcdef";
    std::string out;
    out.reserve(64U);
    for (const std::uint8_t b : bytes) {
        out.push_back(digits[(b >> 4U) & 0x0fU]);
        out.push_back(digits[b & 0x0fU]);
    }
    return out;
}

} // namespace

std::string_view compare_axis_code(CompareAxis axis) noexcept {
    switch (axis) {
    case CompareAxis::inputs:
        return "inputs";
    case CompareAxis::hd:
        return "hd";
    case CompareAxis::audio:
        return "audio";
    case CompareAxis::video:
        return "video";
    case CompareAxis::game_state:
        return "game_state";
    }
    return "unknown";
}

std::optional<CompareAxis> parse_compare_axis(std::string_view token) noexcept {
    if (token == "inputs")
        return CompareAxis::inputs;
    if (token == "hd")
        return CompareAxis::hd;
    if (token == "audio")
        return CompareAxis::audio;
    if (token == "video")
        return CompareAxis::video;
    if (token == "game_state")
        return CompareAxis::game_state;
    return std::nullopt;
}

std::optional<std::vector<CompareAxis>> parse_blocking_axes_list(std::string_view csv) {
    if (csv.empty())
        return std::nullopt;
    std::vector<CompareAxis> axes;
    while (true) {
        const auto comma = csv.find(',');
        const auto token = comma == std::string_view::npos ? csv : csv.substr(0, comma);
        const auto parsed = parse_compare_axis(token);
        if (!parsed.has_value())
            return std::nullopt;
        if (std::find(axes.begin(), axes.end(), *parsed) != axes.end())
            return std::nullopt;
        axes.push_back(*parsed);
        if (comma == std::string_view::npos)
            break;
        csv.remove_prefix(comma + 1U);
    }
    return axes;
}

std::string compute_core_config_digest(std::span<const std::string> core_options,
                                       const std::optional<std::string> &patch,
                                       const std::optional<std::string> &subsystems,
                                       const std::optional<std::string> &mute_buses,
                                       const std::optional<std::string> &video_output,
                                       std::optional<bool> shaders,
                                       const std::optional<std::string> &profile) {
    ContentHasher hasher;
    hash_len_str(hasher, "minos.core_config.v1");
    hash_len_str(hasher, profile.value_or(""));
    hash_len_str(hasher, patch.value_or(""));
    hash_len_str(hasher, subsystems.value_or(""));
    hash_len_str(hasher, mute_buses.value_or(""));
    hash_len_str(hasher, video_output.value_or(""));
    hash_len_str(hasher, shaders.has_value() ? (*shaders ? "on" : "off") : "");
    std::vector<std::string> sorted_opts(core_options.begin(), core_options.end());
    std::sort(sorted_opts.begin(), sorted_opts.end());
    for (const auto &opt : sorted_opts)
        hash_len_str(hasher, opt);
    return hex_sha256(hasher.finish().sha256);
}

} // namespace ayther::minos
