#include "pad_timeline.h"

#include "family_list.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>
#include <utility>

namespace ayther::minos {
namespace {

constexpr std::array<GenesisButton, 12> buttons_table{{
    {"a", 0x0002},
    {"b", 0x0001},
    {"c", 0x0100},
    {"x", 0x0400},
    {"y", 0x0200},
    {"z", 0x0800},
    {"start", 0x0008},
    {"mode", 0x0004},
    {"up", 0x0010},
    {"down", 0x0020},
    {"left", 0x0040},
    {"right", 0x0080},
}};

// Only the seconds a replay can hold; anything longer is rejected before the arithmetic.
constexpr double max_step_seconds = 1'000'000.0;

bool is_space(const char character) noexcept {
    return character == ' ' || character == '\t' || character == '\r' || character == '\f' ||
           character == '\v';
}

std::string_view trim(std::string_view text) noexcept {
    while (!text.empty() && is_space(text.front()))
        text.remove_prefix(1);
    while (!text.empty() && is_space(text.back()))
        text.remove_suffix(1);
    return text;
}

std::string lowered(std::string_view text) {
    std::string result{text};
    for (auto &character : result)
        if (character >= 'A' && character <= 'Z')
            character = static_cast<char>(character - 'A' + 'a');
    return result;
}

// `#` opens a comment at the start of the line or after a blank, outside double quotes, so
// a `#` inside a path stays part of it.
std::string_view without_comment(std::string_view line) noexcept {
    bool quoted = false;
    for (std::size_t index = 0; index < line.size(); ++index) {
        if (line[index] == '"')
            quoted = !quoted;
        else if (!quoted && line[index] == '#' && (index == 0U || is_space(line[index - 1U])))
            return line.substr(0, index);
    }
    return line;
}

// The next blank-separated token and the rest of the line.
std::pair<std::string_view, std::string_view> split_token(std::string_view text) noexcept {
    text = trim(text);
    std::size_t end = 0;
    while (end < text.size() && !is_space(text[end]))
        ++end;
    return {text.substr(0, end), trim(text.substr(end))};
}

std::string_view unquoted(std::string_view text) noexcept {
    if (text.size() >= 2U && text.front() == '"' && text.back() == '"')
        return text.substr(1U, text.size() - 2U);
    return text;
}

struct QuotedToken {
    std::string_view token;
    std::string_view rest;
    bool quoted{};
    bool unclosed_quote{};
};

QuotedToken split_token_or_quoted(std::string_view text) noexcept {
    text = trim(text);
    if (text.empty()) {
        return {};
    }
    if (text.front() == '"') {
        const auto close = text.find('"', 1U);
        if (close == std::string_view::npos) {
            return {{}, {}, true, true};
        }
        return {text.substr(1U, close - 1U), trim(text.substr(close + 1U)), true, false};
    }
    const auto [tok, rest] = split_token(text);
    return {tok, rest, false, false};
}

bool is_known_selectable_family(const std::string_view family_lower) noexcept {
    if (family_lower == "unlisted") {
        return false;
    }
    for (const auto &entry : family_list_entries()) {
        if (entry.name == family_lower) {
            return true;
        }
    }
    return false;
}

bool is_version_char(const char ch) noexcept {
    return (ch >= 'a' && ch <= 'z') || (ch >= '0' && ch <= '9') || ch == '.' || ch == '-' ||
           ch == '+' || is_space(ch);
}

bool is_version_separator(const char ch) noexcept {
    return ch == '.' || ch == '-' || ch == '+' || is_space(ch);
}

std::string selector_key(const std::optional<TimelineStateSelector> &selector) {
    return selector ? selector->normalized : std::string{};
}

std::optional<TimelineDuration> parse_duration(std::string_view text) noexcept {
    const auto value = lowered(text);
    std::string_view number{value};
    TimelineDurationUnit unit{};
    double scale = 1.0;
    if (number.ends_with("ms")) {
        number.remove_suffix(2);
        unit = TimelineDurationUnit::seconds;
        scale = 0.001;
    } else if (number.ends_with("s")) {
        number.remove_suffix(1);
        unit = TimelineDurationUnit::seconds;
    } else if (number.ends_with("f")) {
        number.remove_suffix(1);
        unit = TimelineDurationUnit::frames;
    } else {
        return std::nullopt;
    }
    if (number.empty() || number.front() == '-' || number.front() == '+')
        return std::nullopt;
    const auto *end = number.data() + number.size();
    TimelineDuration duration{unit};
    if (unit == TimelineDurationUnit::frames) {
        std::uint32_t frames{};
        const auto parsed = std::from_chars(number.data(), end, frames);
        if (parsed.ec != std::errc{} || parsed.ptr != end || frames < min_recording_frames ||
            frames > max_recording_frames)
            return std::nullopt;
        duration.frames = frames;
        return duration;
    }
    double seconds{};
    const auto parsed = std::from_chars(number.data(), end, seconds);
    if (parsed.ec != std::errc{} || parsed.ptr != end || !std::isfinite(seconds))
        return std::nullopt;
    seconds *= scale;
    if (seconds <= 0.0 || seconds > max_step_seconds)
        return std::nullopt;
    duration.seconds = seconds;
    return duration;
}

TimelineParseResult failure(const TimelineParseError error, const std::size_t line) {
    TimelineParseResult result;
    result.error = error;
    result.line = line;
    return result;
}

} // namespace

std::span<const GenesisButton> genesis_buttons() noexcept { return buttons_table; }

std::optional<std::uint16_t> parse_timeline_buttons(const std::string_view text) noexcept {
    std::uint16_t mask{};
    std::string_view rest = text;
    if (rest.empty())
        return std::nullopt;
    while (!rest.empty()) {
        const auto plus = rest.find('+');
        const auto name = lowered(rest.substr(0, plus));
        rest = plus == std::string_view::npos ? std::string_view{} : rest.substr(plus + 1U);
        std::uint16_t found{};
        for (const auto &button : buttons_table)
            if (button.name == name)
                found = button.mask;
        if (found == 0U || (mask & found) != 0U)
            return std::nullopt;
        mask = static_cast<std::uint16_t>(mask | found);
        // A trailing `+` names nothing.
        if (plus != std::string_view::npos && rest.empty())
            return std::nullopt;
    }
    return mask;
}

std::optional<std::vector<std::string>> normalize_core_version(const std::string_view version) {
    std::string v = lowered(trim(version));
    if (v.size() >= 2U && v[0] == 'v' && v[1] >= '0' && v[1] <= '9') {
        v.erase(0, 1U);
    }
    for (const char ch : v) {
        if (!is_version_char(ch)) {
            return std::nullopt;
        }
    }
    std::vector<std::string> components;
    std::size_t pos = 0;
    while (pos < v.size()) {
        while (pos < v.size() && is_version_separator(v[pos])) {
            ++pos;
        }
        if (pos >= v.size()) {
            break;
        }
        std::size_t end = pos;
        while (end < v.size() && !is_version_separator(v[end])) {
            ++end;
        }
        components.emplace_back(v.substr(pos, end - pos));
        pos = end;
    }
    if (components.empty()) {
        return std::nullopt;
    }
    return components;
}

std::optional<int> match_state_selector(const TimelineStateSelector &selector,
                                        const std::string_view core_family,
                                        const std::string_view declared_version) {
    if (selector.family != core_family) {
        return std::nullopt;
    }
    if (!selector.version_components) {
        return 1;
    }
    if (declared_version.empty()) {
        return std::nullopt;
    }
    const auto normalized_declared = normalize_core_version(declared_version);
    if (!normalized_declared) {
        return std::nullopt;
    }
    const auto &s = *selector.version_components;
    const auto &d = *normalized_declared;
    if (s.size() <= d.size() && std::equal(s.begin(), s.end(), d.begin())) {
        return 1 + static_cast<int>(s.size());
    }
    return std::nullopt;
}

TimelineStateResolution resolve_timeline_state_for_core(const PadTimeline &timeline,
                                                        const std::filesystem::path &timeline_file,
                                                        const std::string_view core_family,
                                                        const std::string_view declared_version) {
    TimelineStateResolution res;
    if (timeline.start.kind == TimelineStartKind::power_on) {
        res.ok = true;
        res.is_power_on = true;
        return res;
    }

    const TimelineStateEntry *best = nullptr;
    std::size_t best_index = 0;
    int best_specificity = -1;
    for (std::size_t i = 0; i < timeline.start.entries.size(); ++i) {
        const auto &entry = timeline.start.entries[i];
        int specificity = -1;
        if (!entry.selector) {
            specificity = 0;
        } else if (const auto matched =
                       match_state_selector(*entry.selector, core_family, declared_version)) {
            specificity = *matched;
        }
        if (specificity > best_specificity) {
            best = &entry;
            best_index = i;
            best_specificity = specificity;
        }
    }

    if (best == nullptr) {
        std::string entries_list;
        for (std::size_t i = 0; i < timeline.start.entries.size(); ++i) {
            if (i != 0U) {
                entries_list += ',';
            }
            const auto &e = timeline.start.entries[i];
            entries_list += e.selector ? e.selector->normalized : std::string{"any"};
        }
        res.ok = false;
        res.diagnostic =
            "family=" + std::string{core_family} + " version=" +
            (declared_version.empty() ? std::string{"none"} : std::string{declared_version}) +
            " entries=" + entries_list;
        return res;
    }

    res.ok = true;
    res.is_power_on = false;
    res.entry_index = best_index;
    res.selector_text = best->selector ? best->selector->normalized : std::string{"any"};
    res.state_path = resolve_timeline_state_path(timeline_file, best->state_path);
    return res;
}

TimelineParseResult pad_timeline_v2_start_state(TimelineStart &start,
                                                const std::string_view path_args,
                                                const std::size_t line_number) {
    const auto first = split_token_or_quoted(path_args);
    if (first.unclosed_quote || first.token.empty()) {
        return failure(TimelineParseError::invalid_start, line_number);
    }

    TimelineStateEntry entry;
    entry.line = line_number;
    if (first.rest.empty()) {
        entry.state_path = std::string{first.token};
    } else {
        if (first.quoted) {
            return failure(TimelineParseError::unexpected_argument, line_number);
        }
        const auto second = split_token_or_quoted(first.rest);
        if (second.unclosed_quote || second.token.empty()) {
            return failure(TimelineParseError::invalid_start, line_number);
        }
        if (!second.rest.empty()) {
            return failure(TimelineParseError::unexpected_argument, line_number);
        }
        const std::string_view sel_text = first.token;
        const auto at = sel_text.find('@');
        const std::string family = lowered(sel_text.substr(0, at));
        if (!is_known_selectable_family(family)) {
            return failure(TimelineParseError::start_unknown_core_family, line_number);
        }
        TimelineStateSelector selector;
        selector.family = family;
        selector.normalized = family;
        if (at != std::string_view::npos) {
            const std::string_view raw_ver = sel_text.substr(at + 1U);
            auto norm_ver = normalize_core_version(raw_ver);
            if (!norm_ver) {
                return failure(TimelineParseError::start_invalid_core_version, line_number);
            }
            selector.normalized += '@';
            for (std::size_t i = 0; i < norm_ver->size(); ++i) {
                if (i != 0U) {
                    selector.normalized += '.';
                }
                selector.normalized += (*norm_ver)[i];
            }
            selector.version_components = std::move(norm_ver);
        }
        entry.selector = std::move(selector);
        entry.state_path = std::string{second.token};
    }

    if (start.entries.size() >= max_timeline_start_entries) {
        return failure(TimelineParseError::start_limit_exceeded, line_number);
    }
    const std::string new_key = selector_key(entry.selector);
    for (const auto &existing : start.entries) {
        if (selector_key(existing.selector) == new_key) {
            return failure(TimelineParseError::start_duplicate_selector, line_number);
        }
    }
    if (start.entries.empty()) {
        start.state_path = entry.state_path;
    }
    start.kind = TimelineStartKind::state;
    start.entries.push_back(std::move(entry));
    return {};
}

TimelineParseResult parse_pad_timeline(const std::string_view text) {
    if (text.size() > max_timeline_bytes)
        return failure(TimelineParseError::file_too_large, 0U);
    TimelineParseResult result;
    auto &timeline = result.timeline;
    bool saw_significant_line = false;
    bool start_seen = false;
    std::uint16_t held{};
    std::size_t line_number = 0;
    std::string_view remaining = text;
    while (!remaining.empty()) {
        ++line_number;
        const auto newline = remaining.find('\n');
        const auto raw = remaining.substr(0, newline);
        remaining =
            newline == std::string_view::npos ? std::string_view{} : remaining.substr(newline + 1U);
        const auto content = trim(without_comment(raw));
        if (content.empty())
            continue;
        const auto [keyword_text, arguments] = split_token(content);
        const auto keyword = lowered(keyword_text);

        if (!saw_significant_line) {
            saw_significant_line = true;
            if (keyword == "timeline") {
                const auto [ver_text, extra] = split_token(arguments);
                if (ver_text != "2.0" || !extra.empty()) {
                    return failure(TimelineParseError::timeline_version_unsupported, line_number);
                }
                timeline.format_version = TimelineFormatVersion::v2_0;
                continue;
            }
        } else if (keyword == "timeline") {
            return failure(TimelineParseError::unknown_keyword, line_number);
        }

        if (keyword == "start") {
            if (!timeline.steps.empty()) {
                return failure(timeline.format_version == TimelineFormatVersion::v2_0
                                   ? TimelineParseError::start_after_step
                                   : TimelineParseError::start_not_first,
                               line_number);
            }
            const auto [kind_text, path] = split_token(arguments);
            const auto kind = lowered(kind_text);
            if (timeline.format_version == TimelineFormatVersion::v1_0) {
                if (start_seen)
                    return failure(TimelineParseError::start_repeated, line_number);
                start_seen = true;
                if (kind == "power_on") {
                    if (!path.empty())
                        return failure(TimelineParseError::unexpected_argument, line_number);
                    timeline.start = {TimelineStartKind::power_on, {}, {}};
                    continue;
                }
                if (kind == "state") {
                    const auto state = unquoted(path);
                    if (state.empty())
                        return failure(TimelineParseError::invalid_start, line_number);
                    timeline.start.kind = TimelineStartKind::state;
                    timeline.start.state_path = std::string{state};
                    timeline.start.entries = {{std::nullopt, std::string{state}, line_number}};
                    continue;
                }
                return failure(TimelineParseError::invalid_start, line_number);
            }

            // timeline 2.0
            if (kind == "power_on") {
                if (!path.empty())
                    return failure(TimelineParseError::unexpected_argument, line_number);
                if (start_seen) {
                    return failure(timeline.start.kind == TimelineStartKind::power_on
                                       ? TimelineParseError::start_repeated
                                       : TimelineParseError::start_mixed_kinds,
                                   line_number);
                }
                start_seen = true;
                timeline.start = {TimelineStartKind::power_on, {}, {}};
                continue;
            }
            if (kind == "state") {
                if (start_seen && timeline.start.kind == TimelineStartKind::power_on) {
                    return failure(TimelineParseError::start_mixed_kinds, line_number);
                }
                start_seen = true;
                const auto entry_res =
                    pad_timeline_v2_start_state(timeline.start, path, line_number);
                if (entry_res.error != TimelineParseError::none) {
                    return entry_res;
                }
                continue;
            }
            return failure(TimelineParseError::invalid_start, line_number);
        }

        if (timeline.steps.size() == max_timeline_steps)
            return failure(TimelineParseError::too_many_steps, line_number);
        TimelineStep step;
        step.line = line_number;
        if (keyword == "wait") {
            step.kind = TimelineStepKind::wait;
            const auto [duration_text, rest] = split_token(arguments);
            if (duration_text.empty())
                return failure(TimelineParseError::missing_duration, line_number);
            if (!rest.empty())
                return failure(TimelineParseError::unexpected_argument, line_number);
            step.duration = parse_duration(duration_text);
            if (!step.duration)
                return failure(TimelineParseError::invalid_duration, line_number);
            timeline.steps.push_back(std::move(step));
            continue;
        }
        const bool press = keyword == "press";
        const bool hold = keyword == "hold";
        const bool down = keyword == "down";
        const bool up = keyword == "up";
        if (!press && !hold && !down && !up)
            return failure(TimelineParseError::unknown_keyword, line_number);
        const auto [buttons_text, after_buttons] = split_token(arguments);
        if (buttons_text.empty())
            return failure(TimelineParseError::unknown_button, line_number);
        const auto buttons = parse_timeline_buttons(buttons_text);
        if (!buttons)
            return failure(TimelineParseError::unknown_button, line_number);
        step.buttons = *buttons;
        const auto [duration_text, rest] = split_token(after_buttons);
        if (!rest.empty())
            return failure(TimelineParseError::unexpected_argument, line_number);
        if (press || hold) {
            step.kind = TimelineStepKind::press;
            if (duration_text.empty()) {
                if (hold)
                    return failure(TimelineParseError::missing_duration, line_number);
                step.duration =
                    TimelineDuration{TimelineDurationUnit::frames, 0.0, default_press_frames};
            } else {
                step.duration = parse_duration(duration_text);
                if (!step.duration)
                    return failure(TimelineParseError::invalid_duration, line_number);
            }
            timeline.steps.push_back(std::move(step));
            continue;
        }
        if (!duration_text.empty())
            return failure(TimelineParseError::unexpected_argument, line_number);
        if (down) {
            if ((held & step.buttons) != 0U)
                return failure(TimelineParseError::button_already_down, line_number);
            held = static_cast<std::uint16_t>(held | step.buttons);
            step.kind = TimelineStepKind::down;
        } else {
            if ((held & step.buttons) != step.buttons)
                return failure(TimelineParseError::button_not_down, line_number);
            held = static_cast<std::uint16_t>(held & ~step.buttons);
            step.kind = TimelineStepKind::up;
        }
        timeline.steps.push_back(std::move(step));
    }
    if (timeline.steps.empty())
        return failure(TimelineParseError::no_steps, 0U);
    return result;
}

std::string_view timeline_parse_error_code(const TimelineParseError error) noexcept {
    switch (error) {
    case TimelineParseError::none:
        return "none";
    case TimelineParseError::file_too_large:
        return "file_too_large";
    case TimelineParseError::unknown_keyword:
        return "unknown_keyword";
    case TimelineParseError::unknown_button:
        return "unknown_button";
    case TimelineParseError::invalid_duration:
        return "invalid_duration";
    case TimelineParseError::missing_duration:
        return "missing_duration";
    case TimelineParseError::unexpected_argument:
        return "unexpected_argument";
    case TimelineParseError::invalid_start:
        return "invalid_start";
    case TimelineParseError::start_not_first:
        return "start_not_first";
    case TimelineParseError::start_repeated:
        return "start_repeated";
    case TimelineParseError::start_after_step:
        return "start_after_step";
    case TimelineParseError::start_mixed_kinds:
        return "start_mixed_kinds";
    case TimelineParseError::start_limit_exceeded:
        return "start_limit_exceeded";
    case TimelineParseError::start_duplicate_selector:
        return "start_duplicate_selector";
    case TimelineParseError::start_unknown_core_family:
        return "start_unknown_core_family";
    case TimelineParseError::start_invalid_core_version:
        return "start_invalid_core_version";
    case TimelineParseError::timeline_version_unsupported:
        return "timeline_version_unsupported";
    case TimelineParseError::button_already_down:
        return "button_already_down";
    case TimelineParseError::button_not_down:
        return "button_not_down";
    case TimelineParseError::too_many_steps:
        return "too_many_steps";
    case TimelineParseError::no_steps:
        return "no_steps";
    }
    return "invalid_timeline";
}

TimelineCompileResult compile_pad_timeline(const PadTimeline &timeline, const double fps) {
    TimelineCompileResult result;
    result.compiled.fps = fps;
    if (!std::isfinite(fps) || fps <= 0.0 || fps > 1000.0) {
        result.error = TimelineCompileError::invalid_fps;
        return result;
    }
    auto &buttons = result.compiled.buttons;
    std::uint16_t held{};
    for (std::size_t index = 0; index < timeline.steps.size(); ++index) {
        const auto &step = timeline.steps[index];
        if (step.kind == TimelineStepKind::down) {
            held = static_cast<std::uint16_t>(held | step.buttons);
            continue;
        }
        if (step.kind == TimelineStepKind::up) {
            held = static_cast<std::uint16_t>(held & ~step.buttons);
            continue;
        }
        const auto duration = step.duration.value_or(
            TimelineDuration{TimelineDurationUnit::frames, 0.0, default_press_frames});
        std::uint64_t frames{};
        if (duration.unit == TimelineDurationUnit::frames) {
            frames = duration.frames;
        } else {
            const auto rounded = std::llround(duration.seconds * fps);
            frames = rounded <= 0 ? 0U : static_cast<std::uint64_t>(rounded);
        }
        if (frames == 0U) {
            result.error = TimelineCompileError::duration_rounds_to_zero;
            result.line = step.line;
            return result;
        }
        if (buttons.size() + frames > max_recording_frames) {
            result.error = TimelineCompileError::too_many_frames;
            result.line = step.line;
            return result;
        }
        const auto mask = step.kind == TimelineStepKind::press
                              ? static_cast<std::uint16_t>(held | step.buttons)
                              : held;
        result.compiled.spans.push_back({index, static_cast<std::uint32_t>(buttons.size()),
                                         static_cast<std::uint32_t>(frames)});
        buttons.insert(buttons.end(), static_cast<std::size_t>(frames), mask);
    }
    if (buttons.size() < min_recording_frames) {
        result.error = TimelineCompileError::no_frames;
        return result;
    }
    result.compiled.frames = static_cast<std::uint32_t>(buttons.size());
    auto &bytes = result.compiled.input_bytes;
    bytes.reserve(buttons.size() * sizeof(std::uint16_t));
    for (const auto mask : buttons) {
        bytes.push_back(static_cast<std::byte>(mask & 0xffU));
        bytes.push_back(static_cast<std::byte>(mask >> 8U));
    }
    return result;
}

std::optional<TimelinePosition> timeline_position(const CompiledTimeline &compiled,
                                                  const std::uint32_t frame) noexcept {
    for (std::size_t index = 0; index < compiled.spans.size(); ++index) {
        const auto &span = compiled.spans[index];
        if (frame >= span.first_frame && frame - span.first_frame < span.frames)
            return TimelinePosition{index, span.step, span.first_frame + span.frames - frame};
    }
    return std::nullopt;
}

std::string describe_timeline_buttons(const std::uint16_t mask) {
    std::string names;
    for (const auto &button : genesis_buttons()) {
        if ((mask & button.mask) == 0U)
            continue;
        if (!names.empty())
            names.push_back('+');
        names.append(button.name);
    }
    return names.empty() ? std::string{"-"} : names;
}

std::string describe_timeline_step(const TimelineStep &step) {
    std::string text;
    switch (step.kind) {
    case TimelineStepKind::wait:
        text = "wait";
        break;
    case TimelineStepKind::press:
        text = "press";
        break;
    case TimelineStepKind::down:
        text = "down";
        break;
    case TimelineStepKind::up:
        text = "up";
        break;
    }
    if (step.kind != TimelineStepKind::wait)
        text += " " + describe_timeline_buttons(step.buttons);
    if (step.duration) {
        if (step.duration->unit == TimelineDurationUnit::frames) {
            text += " " + std::to_string(step.duration->frames) + "f";
        } else {
            char buffer[32];
            std::snprintf(buffer, sizeof buffer, "%gs", step.duration->seconds);
            text += " ";
            text += buffer;
        }
    }
    return text;
}

std::string_view timeline_compile_error_code(const TimelineCompileError error) noexcept {
    switch (error) {
    case TimelineCompileError::none:
        return "none";
    case TimelineCompileError::invalid_fps:
        return "invalid_fps";
    case TimelineCompileError::duration_rounds_to_zero:
        return "duration_rounds_to_zero";
    case TimelineCompileError::too_many_frames:
        return "too_many_frames";
    case TimelineCompileError::no_frames:
        return "no_frames";
    }
    return "invalid_timeline";
}

RecordingLayout timeline_input_layout(const CompiledTimeline &compiled) noexcept {
    RecordingLayout layout;
    layout.header.version = current_recording_version;
    layout.frame_count = compiled.frames;
    layout.inputs = {0U, static_cast<std::uint64_t>(compiled.frames) * sizeof(std::uint16_t)};
    return layout;
}

RecordingInputSourceResult make_timeline_input_source(const CompiledTimeline &compiled) noexcept {
    return make_recording_input_source(compiled.input_bytes, timeline_input_layout(compiled));
}

std::filesystem::path resolve_timeline_state_path(const std::filesystem::path &timeline_file,
                                                  const std::string_view written) {
    std::filesystem::path state{std::string{written}};
    if (state.is_absolute())
        return state.lexically_normal();
    return (timeline_file.parent_path() / state).lexically_normal();
}

std::filesystem::path timeline_fm_sidecar_path(const std::filesystem::path &state) {
    auto sidecar = state;
    sidecar.replace_extension(".fm");
    return sidecar;
}

std::vector<std::byte> encode_compiled_timeline(const CompiledTimeline &compiled) {
    std::vector<std::byte> out;
    const std::string_view magic = "AYTHTL01";
    out.reserve(8U + 8U + 8U + 8U + compiled.input_bytes.size() + 8U + compiled.spans.size() * 24U);
    for (const char ch : magic)
        out.push_back(static_cast<std::byte>(static_cast<unsigned char>(ch)));
    auto push_le = [&out](auto val) {
        for (std::size_t i = 0; i < sizeof(val); ++i) {
            out.push_back(static_cast<std::byte>(val & 0xffU));
            val >>= 8U;
        }
    };
    std::uint64_t fps_bits{};
    static_assert(sizeof(double) == sizeof(std::uint64_t));
    std::memcpy(&fps_bits, &compiled.fps, sizeof(fps_bits));
    push_le(fps_bits);
    push_le(static_cast<std::uint64_t>(compiled.frames));
    push_le(static_cast<std::uint64_t>(compiled.input_bytes.size()));
    for (const std::byte b : compiled.input_bytes)
        out.push_back(b);
    push_le(static_cast<std::uint64_t>(compiled.spans.size()));
    for (const auto &span : compiled.spans) {
        push_le(static_cast<std::uint64_t>(span.first_frame));
        push_le(static_cast<std::uint64_t>(span.frames));
        push_le(static_cast<std::uint64_t>(span.step));
    }
    return out;
}

std::optional<CompiledTimeline> decode_compiled_timeline(std::span<const std::byte> bytes) {
    const std::string_view magic = "AYTHTL01";
    if (bytes.size() < 8U + 8U + 8U + 8U + 8U)
        return std::nullopt;
    for (std::size_t i = 0; i < magic.size(); ++i) {
        if (std::to_integer<char>(bytes[i]) != magic[i])
            return std::nullopt;
    }
    auto read_u64 = [bytes](std::size_t offset) -> std::uint64_t {
        std::uint64_t val{};
        for (std::size_t i = 0; i < 8U; ++i)
            val |= static_cast<std::uint64_t>(std::to_integer<std::uint8_t>(bytes[offset + i]))
                   << (i * 8U);
        return val;
    };
    std::size_t offset = 8U;
    const std::uint64_t fps_bits = read_u64(offset);
    offset += 8U;
    double fps{};
    std::memcpy(&fps, &fps_bits, sizeof(fps));
    const std::uint64_t frames = read_u64(offset);
    offset += 8U;
    const std::uint64_t input_size = read_u64(offset);
    offset += 8U;
    if (!(fps > 0.0) || frames == 0U || frames > max_recording_frames ||
        input_size != frames * sizeof(std::uint16_t) || input_size > bytes.size() - offset) {
        return std::nullopt;
    }
    CompiledTimeline out;
    out.fps = fps;
    out.frames = static_cast<std::uint32_t>(frames);
    out.input_bytes.resize(static_cast<std::size_t>(input_size));
    out.buttons.resize(static_cast<std::size_t>(frames));
    for (std::size_t i = 0; i < out.input_bytes.size(); ++i)
        out.input_bytes[i] = bytes[offset + i];
    for (std::size_t f = 0; f < out.buttons.size(); ++f) {
        const auto lo = std::to_integer<std::uint16_t>(out.input_bytes[f * 2U]);
        const auto hi = std::to_integer<std::uint16_t>(out.input_bytes[f * 2U + 1U]);
        out.buttons[f] = static_cast<std::uint16_t>(lo | (hi << 8U));
    }
    offset += static_cast<std::size_t>(input_size);
    if (bytes.size() - offset < 8U)
        return std::nullopt;
    const std::uint64_t span_count = read_u64(offset);
    offset += 8U;
    if (span_count > max_recording_frames || span_count * 24U != bytes.size() - offset)
        return std::nullopt;
    out.spans.reserve(static_cast<std::size_t>(span_count));
    for (std::uint64_t i = 0; i < span_count; ++i) {
        const auto first_frame = read_u64(offset);
        const auto frame_count = read_u64(offset + 8U);
        const auto step_index = read_u64(offset + 16U);
        offset += 24U;
        if (first_frame + frame_count > frames)
            return std::nullopt;
        out.spans.push_back({static_cast<std::size_t>(step_index),
                             static_cast<std::uint32_t>(first_frame),
                             static_cast<std::uint32_t>(frame_count)});
    }
    return out;
}

} // namespace ayther::minos
