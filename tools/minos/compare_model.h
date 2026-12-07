#pragma once

#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace ayther::minos {

enum class CompareAxis {
    inputs,
    hd,
    audio,
    video,
    game_state,
};

struct CompareTolerances {
    std::uint32_t hd_max_offset{2U};
    std::uint32_t audio_max_offset{2U};
    std::vector<CompareAxis> blocking{CompareAxis::inputs, CompareAxis::hd, CompareAxis::audio};

    bool operator==(const CompareTolerances &) const = default;
};

struct CompareSideConfig {
    std::string label;
    std::string runtime;
    std::string provider{"libretro"};
    std::string core;
    std::vector<std::string> core_options;

    bool operator==(const CompareSideConfig &) const = default;
};

struct ComparisonRequest {
    CompareSideConfig side_a;
    CompareSideConfig side_b;
    CompareTolerances tolerances;

    bool operator==(const ComparisonRequest &) const = default;
};

[[nodiscard]] std::string_view compare_axis_code(CompareAxis axis) noexcept;
[[nodiscard]] std::optional<CompareAxis> parse_compare_axis(std::string_view token) noexcept;
[[nodiscard]] std::optional<std::vector<CompareAxis>>
parse_blocking_axes_list(std::string_view csv);

[[nodiscard]] std::string compute_core_config_digest(std::span<const std::string> core_options,
                                                     const std::optional<std::string> &patch,
                                                     const std::optional<std::string> &subsystems,
                                                     const std::optional<std::string> &mute_buses,
                                                     const std::optional<std::string> &video_output,
                                                     std::optional<bool> shaders,
                                                     const std::optional<std::string> &profile);

} // namespace ayther::minos
