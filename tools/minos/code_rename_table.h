#pragma once

#include <span>
#include <string_view>

namespace ayther::minos {

enum class RenameEntryKind {
    line_prefix,
    code,
    capability,
    fact_kind,
};

enum class LinePrefix {
    audit = 0,
    diagnostic = 1,
    effective = 2,
    error = 3,
    message = 4,
    query = 5,
    replay = 6,
    status = 7,
    summary = 8,
    usage = 9,
    warning = 10,
};

struct CodeRenameEntry {
    std::string_view old_name;
    std::string_view new_name;
    RenameEntryKind kind;
};

// Single source of truth for the v1 (audio_qa) -> v2 (minos) identifier mapping
// frozen in MD-107 (spec 012, plan §2.9).
[[nodiscard]] std::span<const CodeRenameEntry> code_rename_table() noexcept;

[[nodiscard]] std::string_view line_prefix(LinePrefix prefix) noexcept;

[[nodiscard]] std::string_view rename_line_prefix(std::string_view old_prefix) noexcept;

[[nodiscard]] std::string_view translate_legacy_code(std::string_view old_name) noexcept;

[[nodiscard]] std::string_view rename_entry_kind_name(RenameEntryKind kind) noexcept;

} // namespace ayther::minos
