#pragma once

#include "doki_json.h"

#include <atomic>
#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace ayther::doki {

enum class OptionKind { text, path, choice, unsigned_integer, key_value };

enum class OptionCategory {
    rom,
    take,
    pack,
    environment,
    auxiliary,
    destination,
    presentation,
    language,
};

enum class OptionSide { shared, a, b };

struct OptionDescriptor {
    std::string id;
    std::string flag;
    std::string launcher_field;
    OptionCategory category{OptionCategory::rom};
    OptionKind kind{OptionKind::text};
    OptionSide side{OptionSide::shared};
    bool required{};
    bool repeatable{};
    std::string required_group;
    std::vector<std::string> values;
    std::string default_value;
    std::string invalid_value_error;
    std::vector<std::string> depends_on;
    std::string description_en;
};

[[nodiscard]] std::vector<OptionDescriptor> parse_describe_options(const JsonValue &root);

enum class ValueSource {
    explicit_option,
    play_manifest,
    reference,
    environment,
    default_value,
    generated,
};

enum class MaterialKind { take, timeline };

struct FieldIssue {
    std::string field;
    std::string code;
    std::string diagnostic;
};

struct EffectiveValue {
    std::string key;
    std::string value;
    ValueSource source{ValueSource::explicit_option};
};

struct PreflightResult {
    bool ok{};
    std::vector<FieldIssue> issues;
    std::vector<EffectiveValue> effective;
    std::vector<std::string> diagnostics;
};

struct DokiRequestEntry {
    std::string id;
    std::string flag;
    bool repeatable{};
    std::string value;
    std::vector<std::string> values;
};

struct DokiRequest {
    std::vector<DokiRequestEntry> entries;

    [[nodiscard]] std::string value(std::string_view flag) const;
    [[nodiscard]] std::vector<std::string> values(std::string_view flag) const;
    [[nodiscard]] std::string to_json_object() const;
    [[nodiscard]] std::vector<std::string> to_cli_args() const;
};

enum class PlaybackKind { natural_end, cancelled, failed, interrupted };
enum class TraversalKind { linear, inspection, post_end_inspection };

struct PlaybackOutcome {
    PlaybackKind kind{PlaybackKind::failed};
    std::string diagnostic;
};

struct EvidenceOutcome {
    bool complete{};
    std::vector<std::string> reasons;
};

enum class RequestPhaseKind { validating, admitted, preparing, running, closing, closed };

struct RequestPhase {
    RequestPhaseKind kind{RequestPhaseKind::validating};
    std::size_t take_position{};
};

struct ReplayStateView {
    std::size_t take_position{};
    std::string status;
};

struct TakeOutcome {
    std::size_t position{};
    std::string take;
    MaterialKind kind{MaterialKind::take};
    PlaybackOutcome playback;
    std::optional<TraversalKind> traversal;
    EvidenceOutcome evidence;
};

struct NotStartedTake {
    std::size_t position{};
    std::string take;
    MaterialKind kind{MaterialKind::take};
    std::string reason;
};

using TakeSlotOutcome = std::variant<TakeOutcome, NotStartedTake>;

struct RequestOutcome {
    bool admitted{};
    bool linear_complete{};
    std::vector<TakeSlotOutcome> per_take;
    std::vector<FieldIssue> issues;
};

class CancelToken final {
  public:
    void request_cancel() noexcept { cancelled_.store(true); }
    [[nodiscard]] bool is_cancelled() const noexcept { return cancelled_.load(); }

  private:
    std::atomic<bool> cancelled_{false};
};

} // namespace ayther::doki
