#include "doki_types.h"

#include <algorithm>

namespace ayther::doki {
namespace {

OptionKind parse_kind(std::string_view kind) noexcept {
    if (kind == "path")
        return OptionKind::path;
    if (kind == "choice")
        return OptionKind::choice;
    if (kind == "uint" || kind == "unsigned_integer")
        return OptionKind::unsigned_integer;
    if (kind == "kv" || kind == "key_value")
        return OptionKind::key_value;
    return OptionKind::text;
}

OptionCategory parse_category(std::string_view cat) noexcept {
    if (cat == "take")
        return OptionCategory::take;
    if (cat == "pack")
        return OptionCategory::pack;
    if (cat == "environment")
        return OptionCategory::environment;
    if (cat == "auxiliary")
        return OptionCategory::auxiliary;
    if (cat == "destination")
        return OptionCategory::destination;
    if (cat == "presentation")
        return OptionCategory::presentation;
    if (cat == "language")
        return OptionCategory::language;
    return OptionCategory::rom;
}

OptionSide parse_side(std::string_view side) noexcept {
    if (side == "a")
        return OptionSide::a;
    if (side == "b")
        return OptionSide::b;
    return OptionSide::shared;
}

std::string derive_launcher_field(std::string_view id, std::string_view flag) {
    if (id == "take")
        return "takes";
    if (id == "timeline")
        return "timelines";
    if (id == "core_option" || id == "core-option")
        return "core_options";
    if (!id.empty()) {
        std::string out(id);
        std::replace(out.begin(), out.end(), '-', '_');
        return out;
    }
    if (flag.starts_with("--")) {
        std::string out(flag.substr(2));
        std::replace(out.begin(), out.end(), '-', '_');
        return out;
    }
    return std::string(flag);
}

std::string derive_invalid_error(OptionKind kind) {
    switch (kind) {
    case OptionKind::choice:
        return "invalid_choice";
    case OptionKind::unsigned_integer:
        return "invalid_unsigned_integer";
    case OptionKind::key_value:
        return "invalid_key_value";
    case OptionKind::text:
    case OptionKind::path:
        return "invalid_value";
    }
    return "invalid_value";
}

} // namespace

std::vector<OptionDescriptor> parse_describe_options(const JsonValue &root) {
    std::vector<OptionDescriptor> result;
    const auto *options = root.get_array("options");
    if (options == nullptr) {
        return result;
    }
    for (const auto &item : *options) {
        if (!item.is_object()) {
            continue;
        }
        OptionDescriptor desc;
        desc.id = std::string(item.get_string("id").value_or(""));
        desc.flag = std::string(item.get_string("flag").value_or(""));
        if (desc.flag.empty()) {
            continue;
        }
        desc.launcher_field = derive_launcher_field(desc.id, desc.flag);
        desc.category = parse_category(item.get_string("category").value_or("rom"));
        desc.kind = parse_kind(item.get_string("kind").value_or("text"));
        desc.side = parse_side(item.get_string("side").value_or("shared"));
        desc.required = item.get_bool("required").value_or(false);
        desc.repeatable = item.get_bool("repeatable").value_or(false);
        desc.required_group = std::string(item.get_string("required_group").value_or(""));
        desc.default_value = std::string(item.get_string("default").value_or(""));
        desc.description_en = std::string(item.get_string("description_en").value_or(""));
        desc.invalid_value_error = derive_invalid_error(desc.kind);

        if (const auto *vals = item.get_array("values")) {
            for (const auto &v : *vals) {
                if (v.is_string()) {
                    desc.values.push_back(std::get<std::string>(v.data));
                }
            }
        }
        if (const auto *deps = item.get_array("depends_on")) {
            for (const auto &dep : *deps) {
                if (dep.is_string()) {
                    desc.depends_on.push_back(std::get<std::string>(dep.data));
                }
            }
        }
        result.push_back(std::move(desc));
    }
    return result;
}

std::string DokiRequest::value(std::string_view flag) const {
    for (const auto &e : entries) {
        if (!e.repeatable && e.flag == flag) {
            return e.value;
        }
    }
    return {};
}

std::vector<std::string> DokiRequest::values(std::string_view flag) const {
    for (const auto &e : entries) {
        if (e.repeatable && e.flag == flag) {
            return e.values;
        }
    }
    return {};
}

std::string DokiRequest::to_json_object() const {
    std::string out = "{";
    bool first = true;
    for (const auto &e : entries) {
        const std::string &key = !e.id.empty() ? e.id : e.flag;
        if (e.repeatable) {
            if (e.values.empty()) {
                continue;
            }
            if (!first) {
                out.push_back(',');
            }
            first = false;
            out += json_escape(key);
            out += ":[";
            for (std::size_t i = 0; i < e.values.size(); ++i) {
                if (i != 0U) {
                    out.push_back(',');
                }
                out += json_escape(e.values[i]);
            }
            out.push_back(']');
        } else {
            if (e.value.empty()) {
                continue;
            }
            if (!first) {
                out.push_back(',');
            }
            first = false;
            out += json_escape(key);
            out.push_back(':');
            out += json_escape(e.value);
        }
    }
    out.push_back('}');
    return out;
}

std::vector<std::string> DokiRequest::to_cli_args() const {
    std::vector<std::string> args;
    for (const auto &e : entries) {
        if (e.repeatable) {
            for (const auto &v : e.values) {
                if (!v.empty()) {
                    args.push_back(e.flag);
                    args.push_back(v);
                }
            }
        } else if (!e.value.empty()) {
            args.push_back(e.flag);
            args.push_back(e.value);
        }
    }
    return args;
}

} // namespace ayther::doki
