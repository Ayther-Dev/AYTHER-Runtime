// T-REN-2 (MD-107, RF-1.2, RF-1.3): CodeRenameTable covers every inventoried audio_qa
// identifier and no new_name in the table contains "audio_qa".
#include "code_rename_table.h"

#include <algorithm>
#include <array>
#include <iostream>
#include <set>
#include <string_view>

namespace {

int failures = 0;

void expect(bool condition, std::string_view what) {
    if (!condition) {
        ++failures;
        std::cerr << "FAIL: " << what << '\n';
    }
}

} // namespace

int main() {
    constexpr std::array<std::string_view, 11> kFrozenInventory{{
        "audio_qa_audit",
        "audio_qa_diagnostic",
        "audio_qa_effective",
        "audio_qa_error",
        "audio_qa_message",
        "audio_qa_query",
        "audio_qa_replay",
        "audio_qa_status",
        "audio_qa_summary",
        "audio_qa_usage",
        "audio_qa_warning",
    }};

    const auto table = ayther::minos::code_rename_table();
    expect(!table.empty(), "CodeRenameTable is non-empty");

    std::set<std::string_view> seen_old;
    std::set<std::string_view> seen_new;
    for (const auto &entry : table) {
        expect(!entry.old_name.empty(), "old_name is non-empty");
        expect(!entry.new_name.empty(), "new_name is non-empty");
        expect(entry.new_name.find("audio_qa") == std::string_view::npos,
               "new_name must not contain audio_qa");
        expect(seen_old.insert(entry.old_name).second, "old_name is unique");
        expect(seen_new.insert(entry.new_name).second, "new_name is unique");
    }

    for (const auto old_id : kFrozenInventory) {
        const auto it = std::find_if(table.begin(), table.end(), [old_id](const auto &entry) {
            return entry.old_name == old_id;
        });
        expect(it != table.end(), "frozen inventory entry present in CodeRenameTable");
        if (it != table.end()) {
            expect(ayther::minos::rename_line_prefix(old_id) == it->new_name,
                   "rename_line_prefix matches table entry");
            expect(ayther::minos::translate_legacy_code(old_id) == it->new_name,
                   "translate_legacy_code matches table entry");
        }
    }

    expect(ayther::minos::translate_legacy_code("unknown_option") == "unknown_option",
           "non-renamed code passes through unchanged");

    if (failures != 0) {
        std::cerr << failures << " failure(s)\n";
        return 1;
    }
    return 0;
}
