#include "request_summary_store.h"

#include "legacy/v1_reader.h"
#include "long_path.h"

#include <toml++/toml.hpp>

#include <algorithm>
#include <array>
#include <charconv>
#include <cstddef>
#include <fstream>
#include <iterator>
#include <span>
#include <sstream>
#include <system_error>
#include <utility>

namespace ayther::minos {
namespace {

constexpr std::uintmax_t max_request_summary_bytes = 16U * 1024U * 1024U;

std::string hexadecimal(const std::array<std::uint8_t, 32> &bytes) {
    constexpr std::string_view digits = "0123456789abcdef";
    std::string text(bytes.size() * 2U, '0');
    for (std::size_t index = 0; index < bytes.size(); ++index) {
        text[index * 2U] = digits[bytes[index] >> 4U];
        text[index * 2U + 1U] = digits[bytes[index] & 0x0fU];
    }
    return text;
}

toml::array string_array(const std::vector<std::string> &values) {
    toml::array array;
    for (const auto &value : values)
        array.push_back(value);
    return array;
}

std::optional<CheckTechnicalOutcome> parse_outcome(std::string_view code) noexcept {
    for (const auto outcome :
         {CheckTechnicalOutcome::complete, CheckTechnicalOutcome::incomplete,
          CheckTechnicalOutcome::invalid_request, CheckTechnicalOutcome::preservation_failure,
          CheckTechnicalOutcome::divergent})
        if (check_technical_outcome_code(outcome) == code)
            return outcome;
    return std::nullopt;
}

std::optional<ValueSource> parse_source(std::string_view code) noexcept {
    for (const auto source :
         {ValueSource::explicit_option, ValueSource::play_manifest, ValueSource::reference,
          ValueSource::environment, ValueSource::default_value, ValueSource::generated})
        if (value_source_code(source) == code)
            return source;
    return std::nullopt;
}

bool read_strings(const toml::node_view<const toml::node> node, std::vector<std::string> &out) {
    const auto *array = node.as_array();
    if (array == nullptr)
        return false;
    for (const auto &element : *array) {
        const auto value = element.value<std::string>();
        if (!value)
            return false;
        out.push_back(*value);
    }
    return true;
}

} // namespace

std::filesystem::path request_summary_path(const std::filesystem::path &output,
                                           std::string_view run_id) {
    return output / "requests" / std::string{run_id} / "request-summary.toml";
}

StoredMaterial stored_material(const MaterialPin &pin) {
    return {std::string{material_pin_role_code(pin.role)}, pin.field, pin.path.string(),
            hexadecimal(pin.content.sha256), pin.content.byte_size};
}

std::string format_request_summary(const RequestSummaryDocument &summary) {
    toml::table document{{"schema_version", request_summary_schema_version},
                         {"schema_minor", request_summary_schema_minor},
                         {"kind", "request_summary"},
                         {"request_id", summary.request_id},
                         {"conditions_id", summary.conditions_id},
                         {"run_id", summary.run_id},
                         {"confirmed", summary.confirmed},
                         {"exit_code", static_cast<std::int64_t>(summary.exit_code)},
                         {"linear_complete", summary.linear_complete},
                         {"visual_evaluation", "not_evaluated"}};
    // «Sin pack» is a selection of its own (RF-1.3).
    const bool has_pack =
        std::any_of(summary.materials.begin(), summary.materials.end(),
                    [](const StoredMaterial &material) { return material.role == "pack"; });
    if (!has_pack)
        document.insert("pack", "none");
    toml::array materials;
    for (const auto &material : summary.materials)
        materials.push_back(toml::table{{"role", material.role},
                                        {"field", material.field},
                                        {"path", material.path},
                                        {"sha256", material.sha256},
                                        {"size", std::to_string(material.size)}});
    document.insert("material", std::move(materials));
    toml::array values;
    for (const auto &value : summary.values)
        values.push_back(toml::table{{"key", value.key},
                                     {"value", value.value},
                                     {"source", std::string{value_source_code(value.source)}}});
    document.insert("effective", std::move(values));
    toml::array takes;
    for (const auto &take : summary.takes) {
        toml::table row{{"position", static_cast<std::int64_t>(take.position)},
                        {"path", take.take},
                        {"sha256", take.sha256},
                        {"run_id", take.run_id},
                        {"outcome", take.outcome},
                        {"diagnostic", take.diagnostic},
                        {"playback", take.playback},
                        {"traversal", take.traversal},
                        {"evidence", take.evidence},
                        {"evidence_reasons", string_array(take.evidence_reasons)}};
        // Spec 006: only a pad timeline names its kind; a take row keeps the minor 1 shape.
        if (!take.kind.empty())
            row.insert("kind", take.kind);
        if (!take.state_selector.empty())
            row.insert("state_selector", take.state_selector);
        if (!take.state_family.empty())
            row.insert("state_family", take.state_family);
        if (!take.core_identity.empty())
            row.insert("core_identity", take.core_identity);
        if (!take.side.empty())
            row.insert("side", take.side);
        takes.push_back(std::move(row));
    }
    document.insert("take", std::move(takes));
    if (summary.execution_identity) {
        toml::table exec{
            {"provider", summary.execution_identity->core.provider},
            {"family", summary.execution_identity->core.family},
            {"declared_version", summary.execution_identity->core.declared_version},
            {"binary_digest", summary.execution_identity->core.binary_digest},
            {"config_digest", summary.execution_identity->core.config_digest},
            {"runtime_digest", summary.execution_identity->runtime_digest},
            {"runtime_version", summary.execution_identity->runtime_version},
        };
        if (summary.execution_identity->core.backend_id) {
            exec.insert("backend_id", *summary.execution_identity->core.backend_id);
        }
        document.insert("execution_identity", std::move(exec));
    }
    if (!summary.comparison_report_path.empty() || !summary.comparison_report_sha256.empty()) {
        toml::table cmp{
            {"report", summary.comparison_report_path},
            {"report_sha256", summary.comparison_report_sha256},
        };
        document.insert("comparison", std::move(cmp));
    }
    std::ostringstream output;
    output << document << '\n';
    return output.str();
}

RequestSummaryReadResult parse_request_summary(std::string_view text) {
    try {
        const auto document = toml::parse(text);
        const auto version = document["schema_version"].value<std::int64_t>();
        if (!version)
            return RequestSummaryReadError::invalid;
        const auto minor = document["schema_minor"].value<std::int64_t>();
        const auto dispatch = legacy::classify_summary_version(*version, minor);
        if (dispatch == legacy::EvidenceFormatVersion::unsupported)
            return RequestSummaryReadError::unsupported_version;
        const bool is_v1 = dispatch == legacy::EvidenceFormatVersion::v1;
        RequestSummaryDocument summary;
        const auto kind = document["kind"].value<std::string>();
        const auto request_id = document["request_id"].value<std::string>();
        const auto conditions_id = document["conditions_id"].value<std::string>();
        const auto run_id = document["run_id"].value<std::string>();
        const auto confirmed = document["confirmed"].value<bool>();
        const auto exit_code = document["exit_code"].value<std::int64_t>();
        const auto linear = document["linear_complete"].value<bool>();
        if (kind != "request_summary" || !request_id || !conditions_id || !run_id || !confirmed ||
            !exit_code || !linear)
            return RequestSummaryReadError::invalid;
        summary.request_id = *request_id;
        summary.conditions_id = *conditions_id;
        summary.run_id = *run_id;
        summary.confirmed = *confirmed;
        summary.exit_code = static_cast<int>(*exit_code);
        summary.linear_complete = *linear;
        if (!is_v1) {
            if (const auto *exec = document["execution_identity"].as_table()) {
                ExecutionIdentity eid;
                eid.core.provider = (*exec)["provider"].value_or(std::string{"libretro"});
                eid.core.family = (*exec)["family"].value_or(std::string{});
                eid.core.declared_version = (*exec)["declared_version"].value_or(std::string{});
                eid.core.binary_digest = (*exec)["binary_digest"].value_or(std::string{});
                eid.core.config_digest = (*exec)["config_digest"].value_or(std::string{});
                if (const auto bid = (*exec)["backend_id"].value<std::string>()) {
                    eid.core.backend_id = *bid;
                }
                eid.runtime_digest = (*exec)["runtime_digest"].value_or(std::string{});
                eid.runtime_version = (*exec)["runtime_version"].value_or(std::string{});
                summary.execution_identity = std::move(eid);
            }
            if (const auto *cmp = document["comparison"].as_table()) {
                if (const auto rpath = (*cmp)["report"].value<std::string>())
                    summary.comparison_report_path = *rpath;
                if (const auto rsha = (*cmp)["report_sha256"].value<std::string>())
                    summary.comparison_report_sha256 = *rsha;
            }
        }
        if (const auto *materials = document["material"].as_array()) {
            for (const auto &node : *materials) {
                const auto *table = node.as_table();
                if (table == nullptr)
                    return RequestSummaryReadError::invalid;
                StoredMaterial material;
                const auto role = (*table)["role"].value<std::string>();
                const auto field = (*table)["field"].value<std::string>();
                const auto path = (*table)["path"].value<std::string>();
                const auto sha256 = (*table)["sha256"].value<std::string>();
                const auto size = (*table)["size"].value<std::string>();
                if (!role || !field || !path || !sha256 || !size)
                    return RequestSummaryReadError::invalid;
                const auto parsed =
                    std::from_chars(size->data(), size->data() + size->size(), material.size);
                if (parsed.ec != std::errc{} || parsed.ptr != size->data() + size->size())
                    return RequestSummaryReadError::invalid;
                material.role = *role;
                material.field = *field;
                material.path = *path;
                material.sha256 = *sha256;
                summary.materials.push_back(std::move(material));
            }
        }
        if (const auto *values = document["effective"].as_array()) {
            for (const auto &node : *values) {
                const auto *table = node.as_table();
                if (table == nullptr)
                    return RequestSummaryReadError::invalid;
                const auto key = (*table)["key"].value<std::string>();
                const auto value = (*table)["value"].value<std::string>();
                const auto source = (*table)["source"].value<std::string>();
                const auto parsed_source = source ? parse_source(*source) : std::nullopt;
                if (!key || !value || !parsed_source)
                    return RequestSummaryReadError::invalid;
                summary.values.push_back({*key, *value, *parsed_source});
            }
        }
        const auto *takes = document["take"].as_array();
        if (takes == nullptr)
            return RequestSummaryReadError::invalid;
        for (const auto &node : *takes) {
            const auto *table = node.as_table();
            if (table == nullptr)
                return RequestSummaryReadError::invalid;
            StoredTakeSummary take;
            const auto position = (*table)["position"].value<std::int64_t>();
            const auto path = (*table)["path"].value<std::string>();
            const auto sha256 = (*table)["sha256"].value<std::string>();
            const auto take_run = (*table)["run_id"].value<std::string>();
            const auto outcome = (*table)["outcome"].value<std::string>();
            const auto diagnostic = (*table)["diagnostic"].value<std::string>();
            const auto playback = (*table)["playback"].value<std::string>();
            const auto traversal = (*table)["traversal"].value<std::string>();
            const auto evidence = (*table)["evidence"].value<std::string>();
            if (!position || *position < 0 || !path || !sha256 || !take_run || !outcome ||
                !diagnostic || !playback || !traversal || !evidence ||
                !read_strings((*table)["evidence_reasons"], take.evidence_reasons))
                return RequestSummaryReadError::invalid;
            take.position = static_cast<std::size_t>(*position);
            take.take = *path;
            take.sha256 = *sha256;
            take.run_id = *take_run;
            take.outcome = is_v1 ? legacy::translate_identifier(*outcome) : *outcome;
            take.diagnostic = is_v1 ? legacy::translate_identifier(*diagnostic) : *diagnostic;
            take.playback = is_v1 ? legacy::translate_identifier(*playback) : *playback;
            take.traversal = is_v1 ? legacy::translate_identifier(*traversal) : *traversal;
            take.evidence = is_v1 ? legacy::translate_identifier(*evidence) : *evidence;
            if (is_v1) {
                for (auto &reason : take.evidence_reasons) {
                    reason = legacy::translate_identifier(reason);
                }
            }
            if (const auto row_kind = (*table)["kind"].value<std::string>()) {
                if (*row_kind != "take" && *row_kind != "timeline")
                    return RequestSummaryReadError::invalid;
                take.kind = *row_kind;
            }
            if (const auto sel = (*table)["state_selector"].value<std::string>())
                take.state_selector = *sel;
            if (const auto fam = (*table)["state_family"].value<std::string>())
                take.state_family = *fam;
            if (const auto cid = (*table)["core_identity"].value<std::string>())
                take.core_identity = *cid;
            if (const auto sd = (*table)["side"].value<std::string>())
                take.side = *sd;
            summary.takes.push_back(std::move(take));
        }
        return summary;
    } catch (const toml::parse_error &) {
        return RequestSummaryReadError::invalid;
    }
}

RequestSummaryReadResult read_request_summary(const std::filesystem::path &document_path) {
    // D-12: read through the extended form of the path, which has no MAX_PATH limit.
    const auto path = long_path(document_path);
    std::error_code error;
    if (!std::filesystem::exists(path, error))
        return error ? RequestSummaryReadError::unreadable : RequestSummaryReadError::missing;
    const auto size = std::filesystem::file_size(path, error);
    if (error || size > max_request_summary_bytes)
        return RequestSummaryReadError::unreadable;
    std::ifstream input{path, std::ios::binary};
    if (!input)
        return RequestSummaryReadError::unreadable;
    const std::string text{std::istreambuf_iterator<char>{input}, std::istreambuf_iterator<char>{}};
    if (input.bad())
        return RequestSummaryReadError::unreadable;
    return parse_request_summary(text);
}

DurablePublishResult write_request_summary(const std::filesystem::path &path,
                                           const RequestSummaryDocument &document,
                                           DurablePublicationLimits limits) {
    std::error_code error;
    std::filesystem::create_directories(long_path(path.parent_path()), error);
    if (error)
        return DurablePublishError::invalid_target;
    const auto text = format_request_summary(document);
    return publish_durable_file(path, std::as_bytes(std::span{text.data(), text.size()}), limits);
}

std::optional<CheckTechnicalSummary> technical_summary(const RequestSummaryDocument &document) {
    std::vector<TakeTechnicalResult> results;
    results.reserve(document.takes.size());
    for (const auto &take : document.takes) {
        const auto outcome = parse_outcome(take.outcome);
        if (!outcome)
            return std::nullopt;
        TakeTechnicalResult result;
        result.take_id = take.take;
        result.outcome = *outcome;
        result.diagnostic_code = take.diagnostic;
        result.position = take.position;
        result.side = take.side;
        result.playback = take.playback;
        result.traversal = take.traversal;
        result.evidence = take.evidence;
        results.push_back(std::move(result));
    }
    return summarize_check_results(results);
}

} // namespace ayther::minos
