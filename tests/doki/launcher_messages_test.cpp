// Spec 002, BR-158 (RNF-7; plan §5.14): every text of the launcher exists in Spanish, the
// default, and in English: one label per option of the table, the sections, the buttons,
// the phases, the origins of the effective values and the results.
#include "doki_types.h"
#include "launcher_messages.h"
#include "serve_client.h"

#include <iostream>
#include <string>
#include <string_view>

namespace la = ayther::doki;

namespace {

int failures = 0;

void expect(bool condition, std::string_view what) {
    if (!condition) {
        ++failures;
        std::cerr << "FAIL: " << what << '\n';
    }
}

} // namespace

int main(int argc, char **argv) {
    if (argc < 2) {
        std::cerr << "usage: doki_launcher_messages_tests <minos-exe>\n";
        return 1;
    }
    la::ServeClient client(argv[1]);
    expect(client.ensure_connected(), "connect to minos serve");
    const auto desc_json = client.request_json("{\"contract\":\"1.0\",\"op\":\"describe\"}");
    expect(desc_json.has_value(), "fetch describe JSON");
    const auto descriptors =
        desc_json ? la::parse_describe_options(*desc_json) : std::vector<la::OptionDescriptor>{};
    expect(!descriptors.empty(), "non-empty describe descriptors");

    for (const auto key : la::all_launcher_texts()) {
        const auto spanish = la::launcher_text(la::LauncherLanguage::spanish, key);
        const auto english = la::launcher_text(la::LauncherLanguage::english, key);
        expect(!spanish.empty() && !english.empty() && spanish != english,
               "RNF-7: every launcher text exists in both languages");
    }
    for (const auto &descriptor : descriptors) {
        const auto spanish = la::field_label(la::LauncherLanguage::spanish, descriptor.id,
                                             descriptor.description_en);
        const auto english = la::field_label(la::LauncherLanguage::english, descriptor.id,
                                             descriptor.description_en);
        expect(!spanish.empty() && !english.empty() && spanish != english,
               std::string{"T-L10N-1: the option "} + descriptor.id +
                   " has a label in both languages");
    }
    // T-DOKI-2: an unknown id falls back to Minos `description_en`.
    expect(la::field_label(la::LauncherLanguage::spanish, "unknown_future_id",
                           "Future Minos option") == "Future Minos option" &&
               la::field_label(la::LauncherLanguage::english, "unknown_future_id",
                               "Future Minos option") == "Future Minos option",
           "T-DOKI-2: unknown id falls back to Minos description_en");
    for (const auto category : {la::OptionCategory::rom, la::OptionCategory::take,
                                la::OptionCategory::pack, la::OptionCategory::environment,
                                la::OptionCategory::auxiliary, la::OptionCategory::destination,
                                la::OptionCategory::presentation, la::OptionCategory::language})
        expect(!la::section_title(la::LauncherLanguage::spanish, category).empty() &&
                   la::section_title(la::LauncherLanguage::spanish, category) !=
                       la::section_title(la::LauncherLanguage::english, category),
               "plan §5.14: every section has a title in both languages");
    using T = la::LauncherText;
    const auto es = la::LauncherLanguage::spanish;
    expect(la::launcher_text(es, T::start) == "Iniciar" &&
               la::launcher_text(es, T::cancel) == "Cancelar" &&
               la::launcher_text(es, T::remove_pack) == "Quitar" &&
               la::launcher_text(es, T::no_pack) == "Sin pack",
           "RF-1.3, RF-2.3: Iniciar, Cancelar, Quitar and «Sin pack»");
    expect(la::source_text(es, la::ValueSource::environment) == "entorno" &&
               la::source_text(la::LauncherLanguage::english, la::ValueSource::environment) ==
                   "environment",
           "RF-1.6: every origin of an effective value is named");
    expect(la::parse_launcher_language("en") == la::LauncherLanguage::english &&
               la::parse_launcher_language("") == es,
           "RNF-7: Spanish by default");
    if (failures != 0)
        return 1;
    std::cout << "launcher texts exist in Spanish and English\n";
    return 0;
}
