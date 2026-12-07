#include "family_list.h"

#include <iostream>
#include <string>

namespace qa = ayther::minos;

namespace {

int fail(const std::string &msg) {
    std::cerr << "FAIL: " << msg << "\n";
    return 1;
}

} // namespace

// MD-307 (RF-4.3, plan §2.4): FamilyList 1.0 resolves "Genesis Plus GX" -> "gpgx",
// tessera provider -> "tessera", and unknown library -> "unlisted".
int main() {
    if (qa::family_list_version != "1.0") {
        return fail("expected family_list_version == 1.0");
    }
    if (qa::family_list_entries().size() != 2U) {
        return fail("expected 2 entries in FamilyList 1.0");
    }
    if (qa::resolve_core_family("libretro", "Genesis Plus GX") != "gpgx") {
        return fail("expected 'Genesis Plus GX' -> 'gpgx'");
    }
    if (qa::resolve_core_family("tessera", "") != "tessera" ||
        qa::resolve_core_family("tessera", "anything") != "tessera") {
        return fail("expected tessera provider -> 'tessera'");
    }
    if (qa::resolve_core_family("libretro", "Unknown Core 99") != "unlisted" ||
        qa::resolve_core_family("libretro", "") != "unlisted") {
        return fail("expected unknown libretro library -> 'unlisted'");
    }
    return 0;
}
