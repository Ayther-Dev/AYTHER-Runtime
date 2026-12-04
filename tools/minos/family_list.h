#pragma once

#include <span>
#include <string_view>

namespace ayther::minos {

// Spec 012 (RF-4.3, plan §2.4): FamilyList 1.0 and resolution by provider / libretro library name.
inline constexpr std::string_view family_list_version = "1.0";

struct FamilyEntry {
    std::string_view name;
    std::span<const std::string_view> libretro_names;
};

[[nodiscard]] std::span<const FamilyEntry> family_list_entries() noexcept;

[[nodiscard]] std::string_view resolve_core_family(std::string_view provider,
                                                   std::string_view libretro_library_name) noexcept;

} // namespace ayther::minos
