#include "launcher_view.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <cstdint>
#include <utility>

namespace ayther::doki {
namespace {

constexpr DialogFilter any_file{"*", "*"};

constexpr std::array<OptionCategory, 8> section_order{
    OptionCategory::rom,          OptionCategory::take,      OptionCategory::pack,
    OptionCategory::environment,  OptionCategory::auxiliary, OptionCategory::destination,
    OptionCategory::presentation, OptionCategory::language,
};

std::string invalid_code(const OptionDescriptor &option) { return option.invalid_value_error; }

std::string phase_text(LauncherLanguage language, RequestPhaseKind kind) {
    using enum RequestPhaseKind;
    switch (kind) {
    case validating:
        return std::string{launcher_text(language, LauncherText::phase_validating)};
    case admitted:
        return std::string{launcher_text(language, LauncherText::phase_admitted)};
    case preparing:
        return std::string{launcher_text(language, LauncherText::phase_preparing)};
    case running:
        return std::string{launcher_text(language, LauncherText::phase_running)};
    case closing:
        return std::string{launcher_text(language, LauncherText::phase_closing)};
    case closed:
        return std::string{launcher_text(language, LauncherText::phase_closed)};
    }
    return {};
}

} // namespace

int idle_wait_ms(const bool automated) noexcept { return automated ? 0 : 100; }

DialogSpec dialog_for(std::string_view flag) {
    if (flag == "--rom")
        return {FileDialog::open_file,
                {{"ROM", "md;bin;gen;smd;sms;gg;sfc;smc;nes;gb;gbc;gba;pce;zip;7z"}, any_file}};
    if (flag == "--take")
        return {FileDialog::open_files, {{"AYR", "ayr"}, any_file}};
    // Spec 006 (RF-5): pad timelines are text files, several at once like the takes.
    if (flag == "--timeline")
        return {FileDialog::open_files, {{"Timeline", "timeline;txt"}, any_file}};
    if (flag == "--pack")
        return {FileDialog::open_file, {{"AY", "ay"}, any_file}};
    if (flag == "--runtime")
        return {FileDialog::open_file, {{"EXE", "exe"}, any_file}};
    if (flag == "--core")
        return {FileDialog::open_file, {{"DLL", "dll"}, any_file}};
    if (flag == "--output")
        return {FileDialog::open_folder, {}};
    return {};
}

DialogSpec dialog_for(const LauncherModel &model, std::string_view flag) {
    if (auto spec = dialog_for(flag); spec.kind != FileDialog::none)
        return spec;
    for (const auto &field : model.fields()) {
        if (field.descriptor.flag == flag && field.descriptor.kind == OptionKind::path) {
            return {FileDialog::open_file, {any_file}};
        }
    }
    return {};
}

FieldInput input_for(OptionKind kind) noexcept {
    switch (kind) {
    case OptionKind::text:
        return FieldInput::text;
    case OptionKind::path:
        return FieldInput::path;
    case OptionKind::choice:
        return FieldInput::choice;
    case OptionKind::unsigned_integer:
        return FieldInput::number;
    case OptionKind::key_value:
        return FieldInput::key_value;
    }
    return FieldInput::text;
}

std::vector<LauncherSection> launcher_sections(const std::vector<OptionDescriptor> &descriptors) {
    std::vector<LauncherSection> sections;
    for (const auto category : section_order) {
        LauncherSection section{category, {}};
        for (const auto &option : descriptors)
            if (option.category == category)
                section.fields.push_back({option.id, option.flag, option.launcher_field,
                                          option.description_en, input_for(option.kind),
                                          option.required, option.repeatable, option.values});
        sections.push_back(std::move(section));
    }
    return sections;
}

std::optional<std::string> local_issue(const OptionDescriptor &option, std::string_view value) {
    if (value.empty())
        return std::nullopt;
    switch (option.kind) {
    case OptionKind::choice:
        if (std::find(option.values.begin(), option.values.end(), value) == option.values.end())
            return invalid_code(option);
        break;
    case OptionKind::unsigned_integer: {
        std::uint32_t number{};
        const auto *end = value.data() + value.size();
        const auto [last, error] = std::from_chars(value.data(), end, number);
        if (error != std::errc{} || last != end)
            return invalid_code(option);
        break;
    }
    case OptionKind::key_value: {
        const auto equals = value.find('=');
        if (equals == std::string_view::npos || equals == 0U)
            return invalid_code(option);
        break;
    }
    case OptionKind::text:
    case OptionKind::path:
        break;
    }
    return std::nullopt;
}

std::optional<std::string> field_error(const LauncherModel &model, LauncherLanguage language,
                                       std::string_view flag) {
    const auto found =
        std::find_if(model.fields().begin(), model.fields().end(),
                     [flag](const ModelField &field) { return field.descriptor.flag == flag; });
    if (found == model.fields().end())
        return std::nullopt;
    const auto &option = found->descriptor;
    if (option.repeatable) {
        for (const auto &value : found->values)
            if (auto issue = local_issue(option, value))
                return issue;
    } else if (auto issue = local_issue(option, found->value)) {
        return issue;
    }
    const auto missing = model.missing_required();
    const auto flagged =
        std::find_if(missing.begin(), missing.end(),
                     [flag](const FieldIssue &issue) { return issue.field == flag; });
    if (flagged != missing.end())
        return std::string{launcher_text(language, flagged->code == "missing_required_material"
                                                       ? LauncherText::required_material_missing
                                                       : LauncherText::required_missing)};
    if (auto issue = model.issue_of(flag))
        return issue;
    // The preflight may resolve from the environment what the launcher could not yet.
    if (model.source_of(option.launcher_field))
        return std::nullopt;
    return model.environment_issue(flag);
}

std::vector<SummaryRow> summary_rows(const LauncherModel &model, LauncherLanguage language) {
    std::vector<SummaryRow> rows;
    for (const auto &line : model.summary()) {
        const auto label = field_label(language, line.key);
        rows.push_back({line.key, label.empty() ? line.key : std::string{label},
                        line.no_pack ? std::string{launcher_text(language, LauncherText::no_pack)}
                                     : line.value,
                        std::string{source_text(language, line.source)}});
    }
    return rows;
}

ResultsView results_view(const LauncherModel &model, LauncherLanguage language) {
    ResultsView view;
    for (const auto &row : model.results()) {
        // Spec 006 (RF-5): a pad timeline row says so before its path.
        ResultRowView item{std::to_string(row.position + 1U),
                           row.kind == MaterialKind::timeline
                               ? std::string{field_label(language, "timelines")} + ": " + row.take
                               : row.take,
                           std::string{launcher_text(language, row.playback)},
                           std::string{launcher_text(language, row.traversal)},
                           std::string{launcher_text(language, row.evidence)},
                           {},
                           row.diagnostic};
        for (const auto &reason : row.reasons)
            item.reasons += (item.reasons.empty() ? "" : ", ") + reason;
        view.rows.push_back(std::move(item));
    }
    if (const auto joint = model.joint_result()) {
        view.joint = std::string{launcher_text(language, *joint)};
        view.note = std::string{launcher_text(language, LauncherText::not_a_visual_evaluation)};
    }
    return view;
}

std::string phase_line(const LauncherModel &model, LauncherLanguage language) {
    if (!model.active() && !model.joint_result())
        return std::string{launcher_text(language, LauncherText::phase_idle)};
    auto line = phase_text(language, model.phase().kind);
    if (const auto take = model.current_take())
        line += " · " + std::string{launcher_text(language, LauncherText::current_take)} + ' ' +
                std::to_string(*take + 1U);
    return line;
}

namespace {

std::string_view localize_verdict(const LauncherLanguage language, const std::string_view code) {
    if (code == "equivalent")
        return launcher_text(language, LauncherText::compare_verdict_equivalent);
    if (code == "equivalent_with_offset")
        return launcher_text(language, LauncherText::compare_verdict_equivalent_with_offset);
    if (code == "divergent")
        return launcher_text(language, LauncherText::compare_verdict_divergent);
    if (code == "incomplete")
        return launcher_text(language, LauncherText::compare_verdict_incomplete);
    return code;
}

std::string_view localize_axis(const LauncherLanguage language, const std::string_view code) {
    if (code == "inputs")
        return launcher_text(language, LauncherText::compare_axis_inputs);
    if (code == "hd")
        return launcher_text(language, LauncherText::compare_axis_hd);
    if (code == "audio")
        return launcher_text(language, LauncherText::compare_axis_audio);
    if (code == "video")
        return launcher_text(language, LauncherText::compare_axis_video);
    if (code == "game_state")
        return launcher_text(language, LauncherText::compare_axis_game_state);
    return code;
}

std::string_view localize_outcome(const LauncherLanguage language, const std::string_view code) {
    if (code == "match")
        return launcher_text(language, LauncherText::compare_outcome_match);
    if (code == "offset")
        return launcher_text(language, LauncherText::compare_outcome_offset);
    if (code == "mismatch")
        return launcher_text(language, LauncherText::compare_outcome_mismatch);
    if (code == "empty")
        return launcher_text(language, LauncherText::compare_outcome_empty);
    if (code == "unavailable")
        return launcher_text(language, LauncherText::compare_outcome_unavailable);
    return code;
}

} // namespace

CompareResultsView compare_results_view(const LauncherModel &model,
                                        const LauncherLanguage language) {
    CompareResultsView out;
    const auto &cmp = model.compare_progress();
    if (!cmp)
        return out;

    if (!cmp->current_side.empty()) {
        out.progress = std::string{launcher_text(language, LauncherText::compare_position)} + " " +
                       std::to_string(cmp->current_position + 1U) + " · " +
                       std::string{launcher_text(language, LauncherText::compare_side)} + " " +
                       cmp->current_side;
    }
    if (!cmp->request_verdict.empty()) {
        out.request_verdict = std::string{localize_verdict(language, cmp->request_verdict)};
    }
    for (const auto &pos : cmp->positions) {
        ComparePositionRowView row;
        row.position = std::to_string(pos.position + 1U);
        row.verdict = std::string{localize_verdict(language, pos.verdict)};
        for (const auto &ax : pos.axes) {
            row.axes.push_back({std::string{localize_axis(language, ax.axis)},
                                std::string{localize_outcome(language, ax.outcome)},
                                ax.first_divergence});
        }
        out.positions.push_back(std::move(row));
    }
    return out;
}

} // namespace ayther::doki
