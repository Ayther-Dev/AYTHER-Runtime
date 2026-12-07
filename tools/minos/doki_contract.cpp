#include "doki_contract.h"

#include "check_option_descriptors.h"
#include "check_options.h"
#include "content_hash.h"
#include "effective_values.h"
#include "request_preflight.h"
#include "runtime_process.h"

#include <algorithm>
#include <charconv>
#include <chrono>
#include <filesystem>
#include <map>
#include <memory>
#include <sstream>
#include <thread>
#include <utility>
#include <variant>

namespace ayther::minos {
namespace {

std::pair<std::string, std::optional<std::size_t>> parse_field_ref(const std::string_view field) {
    std::string_view base = field;
    std::optional<std::size_t> index;
    const auto open = field.find('[');
    if (open != std::string_view::npos && field.back() == ']') {
        base = field.substr(0, open);
        const auto num_sv = field.substr(open + 1, field.size() - open - 2);
        std::size_t parsed{};
        const auto res = std::from_chars(num_sv.data(), num_sv.data() + num_sv.size(), parsed);
        if (res.ec == std::errc{} && res.ptr == num_sv.data() + num_sv.size()) {
            index = parsed;
        }
    }
    if (const auto *desc = find_check_option(base)) {
        return {std::string{desc->id}, index};
    }
    if (base.starts_with("--")) {
        base.remove_prefix(2);
    }
    return {std::string{base}, index};
}

void append_issue_to_fields(std::vector<ValidationFieldResult> &fields, const FieldIssue &issue,
                            const std::vector<std::string> &diagnostics) {
    auto [id, index] = parse_field_ref(issue.field);
    auto it = std::find_if(fields.begin(), fields.end(), [&](const ValidationFieldResult &f) {
        return f.id == id && f.index == index;
    });
    if (it == fields.end()) {
        fields.push_back({std::move(id), index, {}, {}});
        it = std::prev(fields.end());
    }
    if (std::find(it->codes.begin(), it->codes.end(), issue.code) == it->codes.end()) {
        it->codes.push_back(issue.code);
    }
    const std::string field_needle = "field=" + issue.field;
    for (const auto &diag : diagnostics) {
        if (diag.find(field_needle) != std::string::npos ||
            diag.find(issue.code) != std::string::npos) {
            if (std::find(it->diagnostics.begin(), it->diagnostics.end(), diag) ==
                it->diagnostics.end()) {
                it->diagnostics.push_back(diag);
            }
        }
    }
}

std::string hex_sha256(const std::array<std::uint8_t, 32> &bytes) {
    static constexpr char digits[] = "0123456789abcdef";
    std::string out(64, '0');
    for (std::size_t i = 0; i < bytes.size(); ++i) {
        out[i * 2] = digits[bytes[i] >> 4U];
        out[i * 2 + 1] = digits[bytes[i] & 0x0fU];
    }
    return out;
}

std::int64_t file_mtime_seconds(const std::filesystem::path &path) noexcept {
    std::error_code ec;
    const auto wt = std::filesystem::last_write_time(path, ec);
    if (ec) {
        return 0;
    }
    return std::chrono::duration_cast<std::chrono::seconds>(wt.time_since_epoch()).count();
}

} // namespace

std::string json_escape(const std::string_view value) {
    std::string out;
    out.reserve(value.size() + 8U);
    for (const unsigned char ch : value) {
        switch (ch) {
        case '"':
            out += "\\\"";
            break;
        case '\\':
            out += "\\\\";
            break;
        case '\b':
            out += "\\b";
            break;
        case '\f':
            out += "\\f";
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
            out.push_back(static_cast<char>(ch));
            break;
        }
    }
    return out;
}

std::vector<std::string> request_map_to_cli_args(const JsonFields &fields,
                                                 const std::string_view prefix) {
    std::vector<std::string> args;
    // Collect array elements grouped by option id, preserving index order.
    struct EntryList {
        std::string id;
        std::map<std::size_t, std::string> values;
    };
    std::vector<EntryList> ordered;
    for (const auto &f : fields.fields()) {
        if (!f.path.starts_with(prefix)) {
            continue;
        }
        const std::string_view rest = std::string_view{f.path}.substr(prefix.size());
        std::string_view id = rest;
        std::size_t idx = 0;
        const auto bracket = rest.find('[');
        if (bracket == std::string_view::npos) {
            if (rest.find('.') != std::string_view::npos) {
                continue;
            }
        } else {
            if (rest.back() != ']') {
                continue;
            }
            id = rest.substr(0, bracket);
            if (id.find('.') != std::string_view::npos) {
                continue;
            }
            const auto idx_sv = rest.substr(bracket + 1, rest.size() - bracket - 2);
            const auto parsed = std::from_chars(idx_sv.data(), idx_sv.data() + idx_sv.size(), idx);
            if (parsed.ec != std::errc{} || parsed.ptr != idx_sv.data() + idx_sv.size()) {
                continue;
            }
        }
        if (f.kind == JsonKind::boolean) {
            if (f.text != "true")
                continue;
            auto it = std::find_if(ordered.begin(), ordered.end(),
                                   [id](const EntryList &e) { return e.id == id; });
            if (it == ordered.end()) {
                ordered.push_back({std::string{id}, {}});
                it = std::prev(ordered.end());
            }
            it->values.emplace(idx, "true");
            continue;
        }
        if (f.kind != JsonKind::string) {
            continue;
        }
        auto it = std::find_if(ordered.begin(), ordered.end(),
                               [id](const EntryList &e) { return e.id == id; });
        if (it == ordered.end()) {
            ordered.push_back({std::string{id}, {}});
            it = std::prev(ordered.end());
        }
        it->values.emplace(idx, f.text);
    }

    for (const auto &entry : ordered) {
        std::string flag;
        const CheckOptionDescriptor *desc = find_check_option_by_id(entry.id);
        if (desc != nullptr) {
            flag = std::string{desc->flag};
        } else {
            flag = "--" + entry.id;
            std::replace(flag.begin() + 2, flag.end(), '_', '-');
        }
        if (desc != nullptr && desc->kind == CheckOptionKind::boolean_flag) {
            if (!entry.values.empty() && entry.values.begin()->second == "true")
                args.push_back(flag);
            continue;
        }
        for (const auto &[idx, value] : entry.values) {
            (void)idx;
            args.push_back(flag);
            args.push_back(value);
        }
    }
    return args;
}

ValidationResult run_validation(const ValidationLevel level, const std::uint64_t token,
                                const JsonFields &fields, const std::string_view prefix) {
    ValidationResult result;
    result.contract = "1.0";
    result.token = token;

    const auto owned_args = request_map_to_cli_args(fields, prefix);
    std::vector<std::string_view> arg_views;
    arg_views.reserve(owned_args.size());
    for (const auto &arg : owned_args) {
        arg_views.push_back(arg);
    }

    const auto form = validate_form(arg_views);
    for (const auto &issue : form.issues) {
        append_issue_to_fields(result.fields, issue, form.diagnostics);
    }
    if (!form.ok()) {
        result.ok = false;
        return result;
    }

    if (level == ValidationLevel::form) {
        result.ok = true;
        return result;
    }

    const auto parsed = parse_check_options(arg_views);
    const auto *options = parsed.options();
    if (options == nullptr) {
        result.ok = false;
        return result;
    }

    const auto resolved = resolve_effective_request(*options, ConditionSources{});
    if (const auto *eff_issues = std::get_if<std::vector<EffectiveIssue>>(&resolved)) {
        for (const auto &ei : *eff_issues) {
            append_issue_to_fields(result.fields, {ei.field, ei.code}, {});
        }
        result.ok = false;
        return result;
    }

    const auto &effective = std::get<EffectiveRequest>(resolved);
    const auto preflight = validate_materials(effective);
    for (const auto &issue : preflight.issues) {
        append_issue_to_fields(result.fields, issue, preflight.diagnostics);
    }
    if (preflight.pins) {
        for (const auto &pin : material_pins(*preflight.pins)) {
            result.cacheable_materials.push_back({pin.path.string(), pin.content.byte_size,
                                                  file_mtime_seconds(pin.path),
                                                  hex_sha256(pin.content.sha256)});
        }
    }
    result.ok = result.fields.empty();
    return result;
}

std::string format_validation_result_json(const ValidationResult &result) {
    std::ostringstream out;
    out << "{\"contract\":\"" << json_escape(result.contract) << "\",\"token\":" << result.token
        << ",\"fields\":[";
    for (std::size_t i = 0; i < result.fields.size(); ++i) {
        if (i != 0U)
            out << ',';
        const auto &f = result.fields[i];
        out << "{\"id\":\"" << json_escape(f.id) << '"';
        if (f.index) {
            out << ",\"index\":" << *f.index;
        }
        out << ",\"codes\":[";
        for (std::size_t c = 0; c < f.codes.size(); ++c) {
            if (c != 0U)
                out << ',';
            out << '"' << json_escape(f.codes[c]) << '"';
        }
        out << "],\"diagnostics\":[";
        for (std::size_t d = 0; d < f.diagnostics.size(); ++d) {
            if (d != 0U)
                out << ',';
            out << '"' << json_escape(f.diagnostics[d]) << '"';
        }
        out << "]}";
    }
    out << "],\"ok\":" << (result.ok ? "true" : "false") << ",\"cacheable_materials\":[";
    for (std::size_t m = 0; m < result.cacheable_materials.size(); ++m) {
        if (m != 0U)
            out << ',';
        const auto &mat = result.cacheable_materials[m];
        out << "{\"path\":\"" << json_escape(mat.path) << "\",\"size\":" << mat.size
            << ",\"mtime\":" << mat.mtime << ",\"digest\":\"" << json_escape(mat.digest) << "\"}";
    }
    out << "]}\n";
    return out.str();
}

std::string format_serve_validation_result_json(const ValidationResult &result) {
    std::ostringstream out;
    out << "{\"contract\":\"" << json_escape(result.contract)
        << "\",\"op\":\"validate\",\"token\":" << result.token << ",\"fields\":[";
    for (std::size_t i = 0; i < result.fields.size(); ++i) {
        if (i != 0U)
            out << ',';
        const auto &f = result.fields[i];
        out << "{\"id\":\"" << json_escape(f.id) << '"';
        if (f.index) {
            out << ",\"index\":" << *f.index;
        }
        out << ",\"codes\":[";
        for (std::size_t c = 0; c < f.codes.size(); ++c) {
            if (c != 0U)
                out << ',';
            out << '"' << json_escape(f.codes[c]) << '"';
        }
        out << "],\"diagnostics\":[";
        for (std::size_t d = 0; d < f.diagnostics.size(); ++d) {
            if (d != 0U)
                out << ',';
            out << '"' << json_escape(f.diagnostics[d]) << '"';
        }
        out << "]}";
    }
    out << "],\"ok\":" << (result.ok ? "true" : "false") << ",\"cacheable_materials\":[";
    for (std::size_t m = 0; m < result.cacheable_materials.size(); ++m) {
        if (m != 0U)
            out << ',';
        const auto &mat = result.cacheable_materials[m];
        out << "{\"path\":\"" << json_escape(mat.path) << "\",\"size\":" << mat.size
            << ",\"mtime\":" << mat.mtime << ",\"digest\":\"" << json_escape(mat.digest) << "\"}";
    }
    out << "]}\n";
    return out.str();
}

std::string process_serve_line(const std::string_view line, const std::string_view minos_version) {
    const auto parsed = parse_json_fields(line);
    if (!parsed) {
        return "{\"contract\":\"1.0\",\"op\":\"error\",\"code\":\"invalid_message\"}\n";
    }
    const auto contract = parsed->string("contract");
    const auto op = parsed->string("op");
    if (!contract || !op) {
        return "{\"contract\":\"1.0\",\"op\":\"error\",\"code\":\"invalid_message\"}\n";
    }
    if (*contract != "1.0") {
        return "{\"contract\":\"1.0\",\"op\":\"error\",\"code\":\"contract_version_unsupported\","
               "\"expected\":[\"1.0\",\"1.0\"],\"found\":\"" +
               json_escape(*contract) + "\"}\n";
    }
    if (*op == "hello") {
        return "{\"contract\":\"1.0\",\"op\":\"hello\",\"minos_version\":\"" +
               json_escape(minos_version) +
               "\",\"contract_range\":[\"1.0\",\"1.0\"],\"families\":\"1.0\"}\n";
    }
    if (*op == "describe") {
        return "{\"contract\":\"1.0\",\"op\":\"describe\",\"options\":" +
               format_check_option_descriptions_json() + "}\n";
    }
    if (*op == "validate") {
        const auto level_str = parsed->string("level");
        const auto token = parsed->unsigned_number("token");
        if (!level_str || !token || (*level_str != "form" && *level_str != "materials") ||
            parsed->find("request") == nullptr) {
            return "{\"contract\":\"1.0\",\"op\":\"error\",\"code\":\"invalid_message\"}\n";
        }
        const auto level =
            *level_str == "form" ? ValidationLevel::form : ValidationLevel::materials;
        const auto result = run_validation(level, *token, *parsed, "request.");
        return format_serve_validation_result_json(result);
    }
    return "{\"contract\":\"1.0\",\"op\":\"error\",\"code\":\"unknown_operation\"}\n";
}

ServeSession::ServeSession(std::string minos_version, std::filesystem::path minos_executable,
                           MaterialValidator custom_validator, CheckLauncher custom_launcher)
    : minos_version_(std::move(minos_version)), minos_executable_(std::move(minos_executable)),
      validator_(std::move(custom_validator)), launcher_(std::move(custom_launcher)) {
    if (!validator_) {
        validator_ = [](const ValidationLevel level, const std::uint64_t token,
                        const JsonFields &fields, const std::string_view prefix,
                        const std::atomic<bool> &) {
            return run_validation(level, token, fields, prefix);
        };
    }
    if (!launcher_) {
        launcher_ = [exe = minos_executable_](const std::vector<std::string> &args) -> int {
            if (exe.empty()) {
                return 3;
            }
            const auto id_res = identify_runtime_binary(exe);
            const auto *identity = std::get_if<RuntimeBinaryIdentity>(&id_res);
            if (identity == nullptr) {
                return 3;
            }
            std::vector<std::wstring> wide_args;
            wide_args.reserve(args.size() + 1U);
            wide_args.emplace_back(L"check");
            for (const auto &a : args) {
                wide_args.push_back(std::filesystem::path{a}.wstring());
            }
            auto launched = launch_runtime_process(*identity, wide_args, {});
            auto *proc = std::get_if<OwnedRuntimeProcess>(&launched);
            if (proc == nullptr) {
                return 3;
            }
            std::int32_t exit_code = 3;
            (void)proc->wait(300000U, exit_code);
            return static_cast<int>(exit_code);
        };
    }
}

std::size_t ServeSession::material_read_count() const noexcept { return material_reads_.load(); }

void ServeSession::run(std::istream &input, std::ostream &output) {
    std::mutex output_mutex;
    auto emit = [&output, &output_mutex](const std::string &msg) {
        std::lock_guard<std::mutex> lock(output_mutex);
        output << msg << std::flush;
    };

    std::thread worker;
    std::shared_ptr<std::atomic<bool>> active_cancel;
    std::uint64_t active_token{0};

    auto join_worker = [&]() {
        if (active_cancel) {
            active_cancel->store(true);
        }
        if (worker.joinable()) {
            worker.join();
        }
        active_cancel.reset();
    };

    std::string line;
    while (std::getline(input, line)) {
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }
        if (line.empty()) {
            continue;
        }
        const auto parsed = parse_json_fields(line);
        if (!parsed) {
            emit("{\"contract\":\"1.0\",\"op\":\"error\",\"code\":\"invalid_message\"}\n");
            continue;
        }
        const auto contract = parsed->string("contract");
        const auto op = parsed->string("op");
        if (!contract || !op) {
            emit("{\"contract\":\"1.0\",\"op\":\"error\",\"code\":\"invalid_message\"}\n");
            continue;
        }
        if (*contract != "1.0") {
            emit("{\"contract\":\"1.0\",\"op\":\"error\",\"code\":\"contract_version_unsupported\","
                 "\"expected\":[\"1.0\",\"1.0\"],\"found\":\"" +
                 json_escape(*contract) + "\"}\n");
            continue;
        }
        if (*op == "hello" || *op == "describe") {
            emit(process_serve_line(line, minos_version_));
            continue;
        }
        if (*op == "cancel") {
            const auto token = parsed->unsigned_number("token");
            if (!token) {
                emit("{\"contract\":\"1.0\",\"op\":\"error\",\"code\":\"invalid_message\"}\n");
                continue;
            }
            bool did_cancel = false;
            if (active_cancel && active_token == *token) {
                active_cancel->store(true);
                did_cancel = true;
            }
            if (did_cancel && worker.joinable()) {
                worker.join();
                active_cancel.reset();
            }
            emit("{\"contract\":\"1.0\",\"op\":\"cancel\",\"token\":" + std::to_string(*token) +
                 ",\"cancelled\":" + (did_cancel ? "true" : "false") + "}\n");
            continue;
        }
        if (*op == "launch") {
            if (parsed->find("request") == nullptr) {
                emit("{\"contract\":\"1.0\",\"op\":\"error\",\"code\":\"invalid_message\"}\n");
                continue;
            }
            const auto args = request_map_to_cli_args(*parsed, "request.");
            const int exit_code = launcher_(args);
            emit("{\"contract\":\"1.0\",\"op\":\"launch\",\"started\":true,\"exit_code\":" +
                 std::to_string(exit_code) + "}\n");
            continue;
        }
        if (*op == "validate") {
            const auto level_str = parsed->string("level");
            const auto token = parsed->unsigned_number("token");
            if (!level_str || !token || (*level_str != "form" && *level_str != "materials") ||
                parsed->find("request") == nullptr) {
                emit("{\"contract\":\"1.0\",\"op\":\"error\",\"code\":\"invalid_message\"}\n");
                continue;
            }
            if (*level_str == "form") {
                const auto res = run_validation(ValidationLevel::form, *token, *parsed, "request.");
                emit(format_serve_validation_result_json(res));
                continue;
            }

            const auto canonical_args = request_map_to_cli_args(*parsed, "request.");
            {
                std::lock_guard<std::mutex> lock(cache_mutex_);
                for (const auto &entry : cache_) {
                    if (entry.canonical_args != canonical_args || entry.materials.empty()) {
                        continue;
                    }
                    bool all_unchanged = true;
                    for (const auto &mat : entry.materials) {
                        std::error_code ec;
                        const auto sz = std::filesystem::file_size(mat.path, ec);
                        const auto mt = file_mtime_seconds(mat.path);
                        if (ec || sz != mat.size || mt != mat.mtime) {
                            all_unchanged = false;
                            break;
                        }
                    }
                    if (all_unchanged) {
                        auto hit = entry.result;
                        hit.token = *token;
                        emit(format_serve_validation_result_json(hit));
                        goto next_line;
                    }
                }
            }

            join_worker();
            active_cancel = std::make_shared<std::atomic<bool>>(false);
            active_token = *token;
            auto cancel_token = active_cancel;
            auto fields_copy = *parsed;
            const auto tok = *token;
            worker =
                std::thread([this, tok, fields_copy = std::move(fields_copy),
                             canonical_args = std::move(canonical_args), cancel_token, &emit]() {
                    material_reads_.fetch_add(1U);
                    auto res = validator_(ValidationLevel::materials, tok, fields_copy, "request.",
                                          *cancel_token);
                    if (cancel_token->load()) {
                        emit("{\"contract\":\"1.0\",\"op\":\"validate\",\"token\":" +
                             std::to_string(tok) +
                             ",\"fields\":[],\"ok\":false,\"cancelled\":true,"
                             "\"cacheable_materials\":[]}\n");
                        return;
                    }
                    if (!res.cacheable_materials.empty()) {
                        std::lock_guard<std::mutex> lock(cache_mutex_);
                        cache_.push_back({canonical_args, res.cacheable_materials, res});
                    }
                    emit(format_serve_validation_result_json(res));
                });
            continue;
        }
        emit("{\"contract\":\"1.0\",\"op\":\"error\",\"code\":\"unknown_operation\"}\n");
    next_line:;
    }

    if (worker.joinable()) {
        worker.join();
    }
}

} // namespace ayther::minos
