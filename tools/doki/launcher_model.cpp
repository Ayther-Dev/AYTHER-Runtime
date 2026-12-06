#include "launcher_model.h"

#include <algorithm>
#include <utility>

namespace ayther::doki {
namespace {

LauncherText playback_text(PlaybackKind kind) noexcept {
    switch (kind) {
    case PlaybackKind::natural_end:
        return LauncherText::playback_natural_end;
    case PlaybackKind::cancelled:
        return LauncherText::playback_cancelled;
    case PlaybackKind::failed:
        return LauncherText::playback_failed;
    case PlaybackKind::interrupted:
        return LauncherText::playback_interrupted;
    }
    return LauncherText::playback_failed;
}

LauncherText traversal_text(std::optional<TraversalKind> kind) noexcept {
    if (!kind)
        return LauncherText::traversal_unknown;
    switch (*kind) {
    case TraversalKind::linear:
        return LauncherText::traversal_linear;
    case TraversalKind::inspection:
        return LauncherText::traversal_inspection;
    case TraversalKind::post_end_inspection:
        return LauncherText::traversal_post_end_inspection;
    }
    return LauncherText::traversal_unknown;
}

// `--take[2]` belongs to the field `--take`.
bool issue_in_field(const FieldIssue &issue, std::string_view flag) {
    if (issue.field == flag)
        return true;
    return issue.field.size() > flag.size() && issue.field.starts_with(flag) &&
           issue.field[flag.size()] == '[';
}

// D-10: a path pasted with Windows "Copy as path" comes between double quotes.
std::string pasted_value(const OptionDescriptor &descriptor, std::string value) {
    return descriptor.kind == OptionKind::path ? unquoted_path(std::move(value)) : value;
}

} // namespace

std::string unquoted_path(std::string value) {
    if (value.size() >= 2U && value.front() == '"' && value.back() == '"')
        return value.substr(1U, value.size() - 2U);
    return value;
}

LauncherModel::LauncherModel(std::vector<OptionDescriptor> descriptors) {
    set_descriptors(std::move(descriptors));
}

void LauncherModel::set_descriptors(std::vector<OptionDescriptor> descriptors) {
    fields_.clear();
    for (auto &descriptor : descriptors) {
        ModelField field;
        field.value = descriptor.default_value;
        field.descriptor = std::move(descriptor);
        fields_.push_back(std::move(field));
    }
    // plan §5.14: the launcher starts in visible presentation.
    if (auto *presentation = find("--presentation"))
        presentation->value = "visible";
    dirty_ = true;
}

std::vector<OptionDescriptor> LauncherModel::descriptors() const {
    std::vector<OptionDescriptor> out;
    out.reserve(fields_.size());
    for (const auto &f : fields_) {
        out.push_back(f.descriptor);
    }
    return out;
}

ModelField *LauncherModel::find(std::string_view flag) {
    const auto found = std::find_if(fields_.begin(), fields_.end(), [flag](const ModelField &f) {
        return f.descriptor.flag == flag;
    });
    return found == fields_.end() ? nullptr : &*found;
}

const ModelField *LauncherModel::find(std::string_view flag) const {
    const auto found = std::find_if(fields_.begin(), fields_.end(), [flag](const ModelField &f) {
        return f.descriptor.flag == flag;
    });
    return found == fields_.end() ? nullptr : &*found;
}

std::string LauncherModel::value(std::string_view flag) const {
    const auto *field = find(flag);
    return field == nullptr ? std::string{} : field->value;
}

void LauncherModel::set(std::string_view flag, std::string value) {
    auto *field = find(flag);
    if (field == nullptr || field->descriptor.repeatable)
        return;
    field->value = pasted_value(field->descriptor, std::move(value));
    dirty_ = true;
}

void LauncherModel::remove_pack() { set("--pack", {}); }

const std::vector<std::string> &LauncherModel::takes() const { return values("--take"); }

void LauncherModel::add_take(std::string path) { add_value("--take", std::move(path)); }

void LauncherModel::remove_take(std::size_t position) { remove_value("--take", position); }

void LauncherModel::move_take(std::size_t from, std::size_t to) { move_value("--take", from, to); }

void LauncherModel::repeat_take(std::size_t position) { repeat_value("--take", position); }

const std::vector<std::string> &LauncherModel::values(std::string_view flag) const {
    static const std::vector<std::string> none;
    const auto *field = find(flag);
    return field == nullptr || !field->descriptor.repeatable ? none : field->values;
}

void LauncherModel::add_value(std::string_view flag, std::string path) {
    auto *field = find(flag);
    if (field == nullptr || !field->descriptor.repeatable)
        return;
    field->values.push_back(pasted_value(field->descriptor, std::move(path)));
    dirty_ = true;
}

void LauncherModel::remove_value(std::string_view flag, std::size_t position) {
    auto *field = find(flag);
    if (field == nullptr || !field->descriptor.repeatable || position >= field->values.size())
        return;
    field->values.erase(field->values.begin() + static_cast<std::ptrdiff_t>(position));
    dirty_ = true;
}

void LauncherModel::move_value(std::string_view flag, std::size_t from, std::size_t to) {
    auto *field = find(flag);
    if (field == nullptr || !field->descriptor.repeatable)
        return;
    auto &list = field->values;
    if (from >= list.size() || to >= list.size() || from == to)
        return;
    auto value = std::move(list[from]);
    list.erase(list.begin() + static_cast<std::ptrdiff_t>(from));
    list.insert(list.begin() + static_cast<std::ptrdiff_t>(to), std::move(value));
    dirty_ = true;
}

void LauncherModel::repeat_value(std::string_view flag, std::size_t position) {
    auto *field = find(flag);
    if (field == nullptr || !field->descriptor.repeatable || position >= field->values.size())
        return;
    field->values.push_back(field->values[position]);
    dirty_ = true;
}

void LauncherModel::set_values(std::string_view flag, std::vector<std::string> values) {
    auto *field = find(flag);
    if (field == nullptr || !field->descriptor.repeatable)
        return;
    for (auto &value : values)
        value = pasted_value(field->descriptor, std::move(value));
    field->values = std::move(values);
    dirty_ = true;
}

void LauncherModel::set_environment(EnvironmentValues environment) {
    environment_ = std::move(environment);
    dirty_ = true;
}

bool LauncherModel::from_environment(std::string_view key) const {
    if (key == "runtime")
        return value("--runtime").empty() && environment_.runtime.has_value();
    if (key == "core")
        return value("--core").empty() && environment_.core.has_value();
    return false;
}

std::optional<std::string> LauncherModel::environment_issue(std::string_view flag) const {
    if (flag == "--core" && value("--core").empty() && !environment_.core)
        return std::string{"core_unresolved"};
    if (flag == "--runtime" && value("--runtime").empty() && !environment_.runtime)
        return std::string{"runtime_not_installed"};
    return std::nullopt;
}

DokiRequest LauncherModel::request() const {
    DokiRequest req;
    for (const auto &field : fields_) {
        const auto &descriptor = field.descriptor;
        DokiRequestEntry entry;
        entry.id = descriptor.id;
        entry.flag = descriptor.flag;
        entry.repeatable = descriptor.repeatable;
        if (descriptor.repeatable) {
            entry.values = field.values;
        } else {
            entry.value = field.value;
            if (descriptor.flag == "--runtime" && from_environment("runtime")) {
                entry.value = *environment_.runtime;
            } else if (descriptor.flag == "--core" && from_environment("core")) {
                entry.value = *environment_.core;
            }
        }
        req.entries.push_back(std::move(entry));
    }
    return req;
}

std::vector<FieldIssue> LauncherModel::missing_required() const {
    std::vector<FieldIssue> missing;
    const auto empty_field = [](const ModelField &field) {
        return field.descriptor.repeatable ? field.values.empty() : field.value.empty();
    };
    for (const auto &field : fields_) {
        const auto &descriptor = field.descriptor;
        if (!descriptor.required)
            continue;
        const bool resolved = descriptor.flag == "--runtime" && from_environment("runtime");
        if (empty_field(field) && !resolved)
            missing.push_back({descriptor.flag, "missing_required_option", {}});
    }
    // Spec 006 (RF-1.1, RF-5): a required group with every member empty flags each member, so
    // both fields show the same error and Start stays disabled.
    std::vector<std::string_view> groups;
    for (const auto &field : fields_) {
        const std::string_view group = field.descriptor.required_group;
        if (group.empty() || std::find(groups.begin(), groups.end(), group) != groups.end())
            continue;
        groups.push_back(group);
        bool any_given = false;
        for (const auto &member : fields_)
            if (member.descriptor.required_group == group && !empty_field(member))
                any_given = true;
        if (any_given)
            continue;
        for (const auto &member : fields_)
            if (member.descriptor.required_group == group)
                missing.push_back({member.descriptor.flag, "missing_required_material", {}});
    }
    return missing;
}

void LauncherModel::revalidate(const Preflighter &preflight) {
    auto result = preflight(request());
    effective_ = std::move(result.effective);
    issues_ = std::move(result.issues);
    diagnostics_ = std::move(result.diagnostics);
    dirty_ = false;
    validation_unavailable_ = false;
}

bool LauncherModel::apply_validation_result(std::uint64_t token, std::uint64_t current_token,
                                            PreflightResult result) {
    if (token != current_token) {
        return false;
    }
    effective_ = std::move(result.effective);
    issues_ = std::move(result.issues);
    diagnostics_ = std::move(result.diagnostics);
    dirty_ = false;
    validation_unavailable_ = false;
    return true;
}

void LauncherModel::set_validation_unavailable(bool unavailable) noexcept {
    validation_unavailable_ = unavailable;
}

void LauncherModel::set_serve_launch_allowed(bool allowed) noexcept {
    serve_launch_allowed_ = allowed;
}

std::optional<std::string> LauncherModel::issue_of(std::string_view flag) const {
    for (const auto &issue : issues_)
        if (issue_in_field(issue, flag))
            return issue.code;
    return std::nullopt;
}

std::optional<std::string> LauncherModel::take_issue(std::size_t position) const {
    return value_issue("--take", position);
}

std::optional<std::string> LauncherModel::value_issue(std::string_view flag,
                                                      std::size_t position) const {
    const auto field = std::string{flag} + "[" + std::to_string(position) + "]";
    for (const auto &issue : issues_)
        if (issue.field == field)
            return issue.code;
    return std::nullopt;
}

std::vector<SummaryLine> LauncherModel::summary() const {
    std::vector<SummaryLine> lines;
    for (const auto &value : effective_) {
        SummaryLine line{value.key, value.value, value.source, false};
        if (from_environment(value.key))
            line.source = ValueSource::environment;
        line.no_pack = value.key == "pack" && value.value == "none";
        lines.push_back(std::move(line));
    }
    for (const auto *key : {"runtime", "core"}) {
        const bool present = std::any_of(lines.begin(), lines.end(),
                                         [key](const SummaryLine &l) { return l.key == key; });
        if (!present && from_environment(key))
            lines.push_back(
                {key, std::string{key} == "runtime" ? *environment_.runtime : *environment_.core,
                 ValueSource::environment, false});
    }
    return lines;
}

std::optional<ValueSource> LauncherModel::source_of(std::string_view key) const {
    for (const auto &line : summary())
        if (line.key == key)
            return line.source;
    if (from_environment(key))
        return ValueSource::environment;
    return std::nullopt;
}

bool LauncherModel::can_start() const {
    return !active_ && !dirty_ && !validation_unavailable_ && serve_launch_allowed_ &&
           missing_required().empty() && issues_.empty();
}

void LauncherModel::on_started() {
    active_ = true;
    phase_ = {RequestPhaseKind::validating, 0};
    current_take_.reset();
    results_.clear();
    joint_.reset();
    run_issues_.clear();
    compare_.reset();
}

void LauncherModel::on_phase(RequestPhase phase) {
    phase_ = phase;
    if (phase.kind == RequestPhaseKind::preparing || phase.kind == RequestPhaseKind::running)
        current_take_ = phase.take_position;
    if (phase.kind == RequestPhaseKind::closed) {
        active_ = false;
        current_take_.reset();
    }
}

void LauncherModel::on_report_line(const std::string_view line) {
    auto next_token = [](std::string_view &sv) -> std::string_view {
        while (!sv.empty() && sv.front() == ' ')
            sv.remove_prefix(1);
        const auto sp = sv.find(' ');
        const auto tok = sv.substr(0, sp);
        sv = sp == std::string_view::npos ? std::string_view{} : sv.substr(sp + 1);
        return tok;
    };
    auto parse_usize = [](std::string_view s) -> std::optional<std::size_t> {
        if (s.empty())
            return std::nullopt;
        std::size_t v = 0;
        for (char c : s) {
            if (c < '0' || c > '9')
                return std::nullopt;
            v = v * 10U + static_cast<std::size_t>(c - '0');
        }
        return v;
    };

    std::string_view rest = line;
    const auto head = next_token(rest);
    if (head == "minos_replay:" || head == "minos_replay") {
        std::optional<std::size_t> pos;
        std::string side;
        while (!rest.empty()) {
            const auto tok = next_token(rest);
            if (tok.starts_with("position=")) {
                pos = parse_usize(tok.substr(9));
            } else if (tok.starts_with("side=")) {
                side = std::string{tok.substr(5)};
            }
        }
        if (!side.empty() || pos.has_value()) {
            if (!compare_)
                compare_.emplace();
            if (pos)
                compare_->current_position = *pos;
            if (!side.empty())
                compare_->current_side = std::move(side);
        }
        return;
    }

    if (head != "minos_compare" && head != "minos_compare:")
        return;

    if (!compare_)
        compare_.emplace();
    const auto kind = next_token(rest);
    if (kind == "request") {
        while (!rest.empty()) {
            const auto tok = next_token(rest);
            if (tok.starts_with("verdict="))
                compare_->request_verdict = std::string{tok.substr(8)};
        }
        return;
    }

    if (!kind.starts_with("position="))
        return;
    const auto pos = parse_usize(kind.substr(9));
    if (!pos)
        return;
    ComparePositionProgress row;
    row.position = *pos;
    while (!rest.empty()) {
        const auto tok = next_token(rest);
        if (tok.starts_with("verdict=")) {
            row.verdict = std::string{tok.substr(8)};
            continue;
        }
        const auto eq = tok.find('=');
        const auto col = tok.find(':', eq == std::string_view::npos ? 0 : eq + 1);
        if (eq != std::string_view::npos && col != std::string_view::npos) {
            row.axes.push_back({std::string{tok.substr(0, eq)},
                                std::string{tok.substr(eq + 1, col - eq - 1)},
                                std::string{tok.substr(col + 1)}});
        }
    }
    compare_->positions.push_back(std::move(row));
}

void LauncherModel::on_finished(const RequestOutcome &outcome) {
    active_ = false;
    phase_ = {RequestPhaseKind::closed, 0};
    current_take_.reset();
    results_.clear();
    for (const auto &slot : outcome.per_take) {
        TakeResultRow row;
        if (const auto *take = std::get_if<TakeOutcome>(&slot)) {
            row.position = take->position;
            row.take = take->take;
            row.kind = take->kind;
            row.playback = playback_text(take->playback.kind);
            row.traversal = traversal_text(take->traversal);
            row.evidence = take->evidence.complete ? LauncherText::evidence_complete
                                                   : LauncherText::evidence_incomplete;
            row.reasons = take->evidence.reasons;
            row.diagnostic = take->playback.diagnostic;
        } else {
            const auto &pending = std::get<NotStartedTake>(slot);
            row.position = pending.position;
            row.take = pending.take;
            row.kind = pending.kind;
            row.diagnostic = pending.reason;
        }
        results_.push_back(std::move(row));
    }
    run_issues_ = outcome.issues;
    joint_ = results_.empty() ? std::nullopt
             : outcome.linear_complete
                 ? std::optional<LauncherText>{LauncherText::joint_linear_complete}
                 : std::optional<LauncherText>{LauncherText::joint_not_linear_complete};
}

std::vector<std::string> apply_prefill(LauncherModel &model, std::string_view text) {
    struct Entry {
        std::string flag;
        std::string value;
        bool repeatable{};
    };
    std::vector<Entry> entries;
    std::vector<std::string> errors;
    while (!text.empty()) {
        const auto end = text.find('\n');
        auto line = text.substr(0, end);
        text = end == std::string_view::npos ? std::string_view{} : text.substr(end + 1);
        if (!line.empty() && line.back() == '\r')
            line.remove_suffix(1);
        if (line.empty())
            continue;
        const auto equals = line.find('=');
        const auto flag = line.substr(0, equals);
        const auto field =
            std::find_if(model.fields().begin(), model.fields().end(),
                         [flag](const ModelField &f) { return f.descriptor.flag == flag; });
        if (equals == std::string_view::npos || !flag.starts_with("--") ||
            field == model.fields().end()) {
            errors.emplace_back(line);
            continue;
        }
        entries.push_back({std::string{flag}, std::string{line.substr(equals + 1)},
                           field->descriptor.repeatable});
    }
    if (!errors.empty())
        return errors;
    std::vector<std::pair<std::string, std::vector<std::string>>> repeated;
    for (auto &entry : entries) {
        if (!entry.repeatable) {
            model.set(entry.flag, std::move(entry.value));
            continue;
        }
        const auto found =
            std::find_if(repeated.begin(), repeated.end(),
                         [&entry](const auto &group) { return group.first == entry.flag; });
        if (found == repeated.end())
            repeated.push_back({entry.flag, {std::move(entry.value)}});
        else
            found->second.push_back(std::move(entry.value));
    }
    for (auto &[flag, values] : repeated)
        model.set_values(flag, std::move(values));
    return errors;
}

} // namespace ayther::doki
