#include "doki_json.h"
#include "doki_types.h"
#include "launcher_model.h"
#include "launcher_view.h"

#include <iostream>
#include <string>

namespace {

int fail(const std::string &msg) {
    std::cerr << "FAIL: " << msg << "\n";
    return 1;
}

} // namespace

// T-DOKI-1: an option added to a `describe` fixture appears in Doki's model and sections
// without touching Doki's source code.
int main() {
    const std::string fixture = R"({
        "contract": "1.0",
        "op": "describe",
        "options": [
            {
                "id": "rom",
                "flag": "--rom",
                "kind": "path",
                "repeatable": false,
                "required": true,
                "depends_on": [],
                "category": "rom",
                "side": "shared",
                "description_en": "ROM path"
            },
            {
                "id": "custom_fixture_opt",
                "flag": "--custom-fixture-opt",
                "kind": "choice",
                "values": ["alpha", "beta"],
                "default": "alpha",
                "repeatable": false,
                "required": false,
                "depends_on": ["rom"],
                "category": "auxiliary",
                "side": "shared",
                "description_en": "Dynamic fixture option from Minos"
            }
        ]
    })";

    const auto parsed = ayther::doki::parse_json(fixture);
    if (!parsed) {
        return fail("failed to parse describe fixture");
    }
    const auto descriptors = ayther::doki::parse_describe_options(*parsed);
    if (descriptors.size() != 2U) {
        return fail("expected 2 descriptors from fixture");
    }

    ayther::doki::LauncherModel model(descriptors);
    if (model.fields().size() != 2U) {
        return fail("expected 2 fields in LauncherModel");
    }
    if (model.value("--custom-fixture-opt") != "alpha") {
        return fail("expected default value 'alpha' for --custom-fixture-opt");
    }
    model.set("--custom-fixture-opt", "beta");
    if (model.value("--custom-fixture-opt") != "beta") {
        return fail("expected updated value 'beta' for --custom-fixture-opt");
    }

    const auto sections = ayther::doki::launcher_sections(model.descriptors());
    bool found_in_auxiliary = false;
    for (const auto &sec : sections) {
        if (sec.category == ayther::doki::OptionCategory::auxiliary) {
            for (const auto &f : sec.fields) {
                if (f.flag == "--custom-fixture-opt" &&
                    f.input == ayther::doki::FieldInput::choice && f.values.size() == 2U) {
                    found_in_auxiliary = true;
                }
            }
        }
    }
    if (!found_in_auxiliary) {
        return fail("--custom-fixture-opt did not appear in auxiliary section");
    }

    return 0;
}
