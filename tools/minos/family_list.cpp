#include "family_list.h"

#include <array>

namespace ayther::minos {
namespace {

constexpr std::array<std::string_view, 1> gpgx_names{"Genesis Plus GX"};

constexpr std::array<FamilyEntry, 2> entries{{
    {"gpgx", gpgx_names},
    {"tessera", {}},
}};

} // namespace

std::span<const FamilyEntry> family_list_entries() noexcept { return entries; }

std::string_view resolve_core_family(const std::string_view provider,
                                     const std::string_view libretro_library_name) noexcept {
    if (provider == "tessera") {
        return "tessera";
    }
    for (const auto &entry : entries) {
        for (const auto &lib_name : entry.libretro_names) {
            if (lib_name == libretro_library_name) {
                return entry.name;
            }
        }
    }
    return "unlisted";
}

} // namespace ayther::minos
