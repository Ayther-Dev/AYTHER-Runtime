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

struct CodeRenameEntry {
    std::string_view old_name;
    std::string_view new_name;
    RenameEntryKind kind;
};

// Single source of truth for the v1 (audio_qa) -> v2 (minos) identifier mapping
// frozen in MD-107 (spec 012, plan §2.9).
[[nodiscard]] std::span<const CodeRenameEntry> code_rename_table() noexcept;

[[nodiscard]] std::string_view rename_line_prefix(std::string_view old_prefix) noexcept;

[[nodiscard]] std::string_view translate_legacy_code(std::string_view old_name) noexcept;

[[nodiscard]] std::string_view rename_entry_kind_name(RenameEntryKind kind) noexcept;

} // namespace ayther::minos
