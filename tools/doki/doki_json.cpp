#include "doki_json.h"

#include <cctype>
#include <charconv>
#include <cstdio>

namespace ayther::doki {
namespace {

class JsonParser final {
  public:
    explicit JsonParser(std::string_view input) : input_(input) {}

    std::optional<JsonValue> parse() {
        skip_ws();
        auto val = parse_value();
        if (!val) {
            return std::nullopt;
        }
        skip_ws();
        if (pos_ != input_.size()) {
            return std::nullopt;
        }
        return val;
    }

  private:
    void skip_ws() noexcept {
        while (pos_ < input_.size() &&
               std::isspace(static_cast<unsigned char>(input_[pos_])) != 0) {
            ++pos_;
        }
    }

    std::optional<JsonValue> parse_value() {
        skip_ws();
        if (pos_ >= input_.size()) {
            return std::nullopt;
        }
        const char ch = input_[pos_];
        if (ch == '{') {
            return parse_object();
        }
        if (ch == '[') {
            return parse_array();
        }
        if (ch == '"') {
            auto s = parse_string();
            if (!s) {
                return std::nullopt;
            }
            return JsonValue{std::move(*s)};
        }
        if (ch == 't') {
            if (input_.substr(pos_, 4) == "true") {
                pos_ += 4;
                return JsonValue{true};
            }
            return std::nullopt;
        }
        if (ch == 'f') {
            if (input_.substr(pos_, 5) == "false") {
                pos_ += 5;
                return JsonValue{false};
            }
            return std::nullopt;
        }
        if (ch == 'n') {
            if (input_.substr(pos_, 4) == "null") {
                pos_ += 4;
                return JsonValue{nullptr};
            }
            return std::nullopt;
        }
        if (ch == '-' || std::isdigit(static_cast<unsigned char>(ch)) != 0) {
            return parse_number();
        }
        return std::nullopt;
    }

    std::optional<std::string> parse_string() {
        if (pos_ >= input_.size() || input_[pos_] != '"') {
            return std::nullopt;
        }
        ++pos_;
        std::string out;
        while (pos_ < input_.size()) {
            const char ch = input_[pos_++];
            if (ch == '"') {
                return out;
            }
            if (ch == '\\') {
                if (pos_ >= input_.size()) {
                    return std::nullopt;
                }
                const char esc = input_[pos_++];
                switch (esc) {
                case '"':
                    out.push_back('"');
                    break;
                case '\\':
                    out.push_back('\\');
                    break;
                case '/':
                    out.push_back('/');
                    break;
                case 'b':
                    out.push_back('\b');
                    break;
                case 'f':
                    out.push_back('\f');
                    break;
                case 'n':
                    out.push_back('\n');
                    break;
                case 'r':
                    out.push_back('\r');
                    break;
                case 't':
                    out.push_back('\t');
                    break;
                case 'u': {
                    if (pos_ + 4 > input_.size()) {
                        return std::nullopt;
                    }
                    unsigned int cp = 0;
                    auto [ptr, ec] =
                        std::from_chars(input_.data() + pos_, input_.data() + pos_ + 4, cp, 16);
                    if (ec != std::errc{} || ptr != input_.data() + pos_ + 4) {
                        return std::nullopt;
                    }
                    pos_ += 4;
                    if (cp < 0x80U) {
                        out.push_back(static_cast<char>(cp));
                    } else if (cp < 0x800U) {
                        out.push_back(static_cast<char>(0xC0U | (cp >> 6U)));
                        out.push_back(static_cast<char>(0x80U | (cp & 0x3FU)));
                    } else {
                        out.push_back(static_cast<char>(0xE0U | (cp >> 12U)));
                        out.push_back(static_cast<char>(0x80U | ((cp >> 6U) & 0x3FU)));
                        out.push_back(static_cast<char>(0x80U | (cp & 0x3FU)));
                    }
                    break;
                }
                default:
                    return std::nullopt;
                }
            } else {
                out.push_back(ch);
            }
        }
        return std::nullopt;
    }

    std::optional<JsonValue> parse_number() {
        const std::size_t start = pos_;
        if (input_[pos_] == '-') {
            ++pos_;
        }
        while (pos_ < input_.size() &&
               std::isdigit(static_cast<unsigned char>(input_[pos_])) != 0) {
            ++pos_;
        }
        std::int64_t val = 0;
        auto [ptr, ec] = std::from_chars(input_.data() + start, input_.data() + pos_, val);
        if (ec != std::errc{} || ptr != input_.data() + pos_) {
            return std::nullopt;
        }
        return JsonValue{val};
    }

    std::optional<JsonValue> parse_array() {
        ++pos_;
        JsonArray arr;
        skip_ws();
        if (pos_ < input_.size() && input_[pos_] == ']') {
            ++pos_;
            return JsonValue{std::move(arr)};
        }
        while (pos_ < input_.size()) {
            auto item = parse_value();
            if (!item) {
                return std::nullopt;
            }
            arr.push_back(std::move(*item));
            skip_ws();
            if (pos_ >= input_.size()) {
                return std::nullopt;
            }
            if (input_[pos_] == ']') {
                ++pos_;
                return JsonValue{std::move(arr)};
            }
            if (input_[pos_] != ',') {
                return std::nullopt;
            }
            ++pos_;
        }
        return std::nullopt;
    }

    std::optional<JsonValue> parse_object() {
        ++pos_;
        JsonObject obj;
        skip_ws();
        if (pos_ < input_.size() && input_[pos_] == '}') {
            ++pos_;
            return JsonValue{std::move(obj)};
        }
        while (pos_ < input_.size()) {
            skip_ws();
            auto key = parse_string();
            if (!key) {
                return std::nullopt;
            }
            skip_ws();
            if (pos_ >= input_.size() || input_[pos_] != ':') {
                return std::nullopt;
            }
            ++pos_;
            auto val = parse_value();
            if (!val) {
                return std::nullopt;
            }
            obj.insert_or_assign(std::move(*key), std::move(*val));
            skip_ws();
            if (pos_ >= input_.size()) {
                return std::nullopt;
            }
            if (input_[pos_] == '}') {
                ++pos_;
                return JsonValue{std::move(obj)};
            }
            if (input_[pos_] != ',') {
                return std::nullopt;
            }
            ++pos_;
        }
        return std::nullopt;
    }

    std::string_view input_;
    std::size_t pos_{0};
};

} // namespace

const JsonValue *JsonValue::get(std::string_view key) const noexcept {
    const auto *obj = std::get_if<JsonObject>(&data);
    if (obj == nullptr) {
        return nullptr;
    }
    const auto it = obj->find(key);
    if (it == obj->end()) {
        return nullptr;
    }
    return &it->second;
}

std::optional<std::string_view> JsonValue::get_string(std::string_view key) const noexcept {
    const auto *val = get(key);
    if (val == nullptr) {
        return std::nullopt;
    }
    if (const auto *s = std::get_if<std::string>(&val->data)) {
        return std::string_view(*s);
    }
    return std::nullopt;
}

std::optional<bool> JsonValue::get_bool(std::string_view key) const noexcept {
    const auto *val = get(key);
    if (val == nullptr) {
        return std::nullopt;
    }
    if (const auto *b = std::get_if<bool>(&val->data)) {
        return *b;
    }
    return std::nullopt;
}

std::optional<std::int64_t> JsonValue::get_int(std::string_view key) const noexcept {
    const auto *val = get(key);
    if (val == nullptr) {
        return std::nullopt;
    }
    if (const auto *i = std::get_if<std::int64_t>(&val->data)) {
        return *i;
    }
    return std::nullopt;
}

const JsonArray *JsonValue::get_array(std::string_view key) const noexcept {
    const auto *val = get(key);
    if (val == nullptr) {
        return nullptr;
    }
    return std::get_if<JsonArray>(&val->data);
}

const JsonObject *JsonValue::get_object(std::string_view key) const noexcept {
    const auto *val = get(key);
    if (val == nullptr) {
        return nullptr;
    }
    return std::get_if<JsonObject>(&val->data);
}

std::optional<JsonValue> parse_json(std::string_view input) { return JsonParser(input).parse(); }

std::string json_escape(std::string_view text) {
    std::string out;
    out.reserve(text.size() + 2);
    out.push_back('"');
    for (const unsigned char ch : text) {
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
            if (ch < 0x20U) {
                char buf[7];
                std::snprintf(buf, sizeof(buf), "\\u%04x", ch);
                out += buf;
            } else {
                out.push_back(static_cast<char>(ch));
            }
            break;
        }
    }
    out.push_back('"');
    return out;
}

} // namespace ayther::doki
