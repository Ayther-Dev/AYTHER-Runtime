#pragma once

#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace ayther::doki {

struct JsonValue;
using JsonArray = std::vector<JsonValue>;
using JsonObject = std::map<std::string, JsonValue, std::less<>>;

struct JsonValue {
    using Storage =
        std::variant<std::nullptr_t, bool, std::int64_t, std::string, JsonArray, JsonObject>;
    Storage data{nullptr};

    [[nodiscard]] bool is_null() const noexcept {
        return std::holds_alternative<std::nullptr_t>(data);
    }
    [[nodiscard]] bool is_bool() const noexcept { return std::holds_alternative<bool>(data); }
    [[nodiscard]] bool is_int() const noexcept {
        return std::holds_alternative<std::int64_t>(data);
    }
    [[nodiscard]] bool is_string() const noexcept {
        return std::holds_alternative<std::string>(data);
    }
    [[nodiscard]] bool is_array() const noexcept { return std::holds_alternative<JsonArray>(data); }
    [[nodiscard]] bool is_object() const noexcept {
        return std::holds_alternative<JsonObject>(data);
    }

    [[nodiscard]] const JsonValue *get(std::string_view key) const noexcept;
    [[nodiscard]] std::optional<std::string_view> get_string(std::string_view key) const noexcept;
    [[nodiscard]] std::optional<bool> get_bool(std::string_view key) const noexcept;
    [[nodiscard]] std::optional<std::int64_t> get_int(std::string_view key) const noexcept;
    [[nodiscard]] const JsonArray *get_array(std::string_view key) const noexcept;
    [[nodiscard]] const JsonObject *get_object(std::string_view key) const noexcept;
};

[[nodiscard]] std::optional<JsonValue> parse_json(std::string_view input);
[[nodiscard]] std::string json_escape(std::string_view text);

} // namespace ayther::doki
