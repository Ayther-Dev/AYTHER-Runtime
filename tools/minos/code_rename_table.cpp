#include "code_rename_table.h"

#include <array>

namespace ayther::minos {

namespace {

constexpr std::array<CodeRenameEntry, 11> kCodeRenameEntries{{
    {"audio_qa_audit", "minos_audit", RenameEntryKind::line_prefix},
    {"audio_qa_diagnostic", "minos_diagnostic", RenameEntryKind::line_prefix},
    {"audio_qa_effective", "minos_effective", RenameEntryKind::line_prefix},
    {"audio_qa_error", "minos_error", RenameEntryKind::line_prefix},
    {"audio_qa_message", "minos_message", RenameEntryKind::line_prefix},
    {"audio_qa_query", "minos_query", RenameEntryKind::line_prefix},
    {"audio_qa_replay", "minos_replay", RenameEntryKind::line_prefix},
    {"audio_qa_status", "minos_status", RenameEntryKind::line_prefix},
    {"audio_qa_summary", "minos_summary", RenameEntryKind::line_prefix},
    {"audio_qa_usage", "minos_usage", RenameEntryKind::line_prefix},
    {"audio_qa_warning", "minos_warning", RenameEntryKind::line_prefix},
}};

} // namespace

std::span<const CodeRenameEntry> code_rename_table() noexcept { return kCodeRenameEntries; }

std::string_view line_prefix(LinePrefix prefix) noexcept {
    const auto index = static_cast<std::size_t>(prefix);
    if (index < kCodeRenameEntries.size()) {
        return kCodeRenameEntries[index].new_name;
    }
    return kCodeRenameEntries[3].new_name;
}

std::string_view rename_line_prefix(std::string_view old_prefix) noexcept {
    for (const auto &entry : kCodeRenameEntries) {
        if (entry.kind == RenameEntryKind::line_prefix && entry.old_name == old_prefix) {
            return entry.new_name;
        }
    }
    return old_prefix;
}

std::string_view translate_legacy_code(std::string_view old_name) noexcept {
    for (const auto &entry : kCodeRenameEntries) {
        if (entry.old_name == old_name) {
            return entry.new_name;
        }
    }
    return old_name;
}

std::string_view rename_entry_kind_name(RenameEntryKind kind) noexcept {
    switch (kind) {
    case RenameEntryKind::line_prefix:
        return "line_prefix";
    case RenameEntryKind::code:
        return "code";
    case RenameEntryKind::capability:
        return "capability";
    case RenameEntryKind::fact_kind:
        return "fact_kind";
    }
    return "unknown";
}

} // namespace ayther::minos
