#include "launcher_messages.h"

#include <array>

namespace ayther::doki {
namespace {

struct Text {
    LauncherText key;
    std::string_view spanish;
    std::string_view english;
};

constexpr std::array texts{
    Text{LauncherText::window_title, "AYTHER — Comprobación de replays", "AYTHER — Replay check"},
    Text{LauncherText::start, "Iniciar", "Start"},
    Text{LauncherText::cancel, "Cancelar", "Cancel"},
    Text{LauncherText::remove_pack, "Quitar", "Remove"},
    Text{LauncherText::choose_file, "Elegir…", "Choose…"},
    Text{LauncherText::add_take, "Añadir toma", "Add take"},
    Text{LauncherText::remove_take, "Quitar toma", "Remove take"},
    Text{LauncherText::add_timeline, "Añadir guion", "Add timeline"},
    Text{LauncherText::remove_timeline, "Quitar guion", "Remove timeline"},
    Text{LauncherText::move_up, "Subir", "Move up"},
    Text{LauncherText::move_down, "Bajar", "Move down"},
    Text{LauncherText::repeat_take, "Repetir", "Repeat"},
    Text{LauncherText::no_pack, "Sin pack", "No pack"},
    Text{LauncherText::no_takes, "Ninguna toma seleccionada", "No take selected"},
    Text{LauncherText::no_timelines, "Ningún guion de mando seleccionado",
         "No pad timeline selected"},
    Text{LauncherText::summary_title, "Valores efectivos", "Effective values"},
    Text{LauncherText::issues_title, "Errores e incompatibilidades",
         "Errors and incompatibilities"},
    Text{LauncherText::results_title, "Resultados", "Results"},
    Text{LauncherText::required_missing, "Campo obligatorio", "Required field"},
    Text{LauncherText::required_material_missing, "Hace falta una toma o un guion de mando",
         "A take or a pad timeline is required"},
    Text{LauncherText::phase_idle, "Lista", "Ready"},
    Text{LauncherText::phase_validating, "Validando", "Validating"},
    Text{LauncherText::phase_admitted, "Admitida", "Admitted"},
    Text{LauncherText::phase_preparing, "Preparando la toma", "Preparing the take"},
    Text{LauncherText::phase_running, "Reproduciendo la toma", "Playing the take"},
    Text{LauncherText::phase_closing, "Cerrando", "Closing"},
    Text{LauncherText::phase_closed, "Terminada", "Finished"},
    Text{LauncherText::current_take, "Toma en curso", "Current take"},
    Text{LauncherText::playback, "Reproducción", "Playback"},
    Text{LauncherText::traversal, "Recorrido", "Traversal"},
    Text{LauncherText::evidence, "Evidencia", "Evidence"},
    Text{LauncherText::playback_natural_end, "Fin natural", "Natural end"},
    Text{LauncherText::playback_cancelled, "Cancelada", "Cancelled"},
    Text{LauncherText::playback_failed, "Fallida", "Failed"},
    Text{LauncherText::playback_interrupted, "Interrumpida", "Interrupted"},
    Text{LauncherText::playback_not_started, "No iniciada", "Not started"},
    Text{LauncherText::traversal_linear, "Lineal", "Linear"},
    Text{LauncherText::traversal_inspection, "Con inspección", "With inspection"},
    Text{LauncherText::traversal_post_end_inspection, "Inspección posterior",
         "Post-end inspection"},
    Text{LauncherText::traversal_unknown, "Desconocido", "Unknown"},
    Text{LauncherText::evidence_complete, "Completa", "Complete"},
    Text{LauncherText::evidence_incomplete, "Incompleta", "Incomplete"},
    Text{LauncherText::joint_linear_complete,
         "Todas las tomas se reprodujeron de forma lineal y completa",
         "Every take was played linearly and completely"},
    Text{LauncherText::joint_not_linear_complete,
         "La solicitud no se reprodujo entera de forma lineal",
         "The request was not played entirely and linearly"},
    Text{LauncherText::not_a_visual_evaluation, "Un resultado técnico no es una evaluación visual",
         "A technical result is not a visual evaluation"},
    Text{LauncherText::validation_unavailable, "Validación no disponible",
         "Validation unavailable"},
    Text{LauncherText::compare_position, "Posición", "Position"},
    Text{LauncherText::compare_side, "Lado", "Side"},
    Text{LauncherText::compare_verdict_equivalent, "Equivalente", "Equivalent"},
    Text{LauncherText::compare_verdict_equivalent_with_offset, "Equivalente con desfase",
         "Equivalent with offset"},
    Text{LauncherText::compare_verdict_divergent, "Divergente", "Divergent"},
    Text{LauncherText::compare_verdict_incomplete, "Incompleta", "Incomplete"},
    Text{LauncherText::compare_axis_inputs, "Entradas", "Inputs"},
    Text{LauncherText::compare_axis_hd, "Capa HD", "HD layer"},
    Text{LauncherText::compare_axis_audio, "Pista de audio", "Audio track"},
    Text{LauncherText::compare_axis_video, "Vídeo", "Video"},
    Text{LauncherText::compare_axis_game_state, "Estado del juego", "Game state"},
    Text{LauncherText::compare_outcome_match, "Coincide", "Match"},
    Text{LauncherText::compare_outcome_offset, "Desfase", "Offset"},
    Text{LauncherText::compare_outcome_mismatch, "Diverge", "Mismatch"},
    Text{LauncherText::compare_outcome_empty, "Vacío", "Empty"},
    Text{LauncherText::compare_outcome_unavailable, "No disponible", "Unavailable"},
};

struct FieldText {
    std::string_view field;
    std::string_view spanish;
    std::string_view english;
};

constexpr std::array field_texts{
    FieldText{"runtime", "Runtime", "Runtime executable"},
    FieldText{"provider", "Proveedor", "Provider"},
    FieldText{"rom", "ROM", "ROM file"},
    FieldText{"core", "Core", "Libretro core"},
    FieldText{"reference", "Referencia", "Reference"},
    FieldText{"play_manifest", "Manifiesto de Play", "Play manifest"},
    FieldText{"pack", "Pack", "HD pack"},
    FieldText{"output", "Destino de la evidencia", "Evidence destination"},
    FieldText{"request_id", "Identidad de la solicitud", "Request identity"},
    FieldText{"language", "Idioma", "Language"},
    FieldText{"trust_registry", "Registro de confianza", "Trust registry"},
    FieldText{"presentation", "Presentación", "Presentation"},
    FieldText{"at_end", "Al terminar", "At the end"},
    FieldText{"pack_mode", "Modo del pack", "Pack mode"},
    FieldText{"take", "Tomas", "Takes"},
    FieldText{"takes", "Tomas", "Takes"},
    FieldText{"timeline", "Guiones de mando", "Pad timelines"},
    FieldText{"timelines", "Guiones de mando", "Pad timelines"},
    FieldText{"profile", "Perfil", "Profile"},
    FieldText{"profile_effective", "Perfil efectivo", "Effective profile"},
    FieldText{"subsystems", "Subsistemas", "Subsystems"},
    FieldText{"mute_buses", "Buses silenciados", "Muted buses"},
    FieldText{"video_output", "Salida de vídeo", "Video output"},
    FieldText{"patch", "Parche", "Patch"},
    FieldText{"shaders", "Shaders de presentación", "Presentation shaders"},
    FieldText{"core_option", "Opciones del core", "Core options"},
    FieldText{"core_options", "Opciones del core", "Core options"},
    FieldText{"compare", "Comparar lados", "Compare sides"},
    FieldText{"b_runtime", "Runtime (lado b)", "Runtime (side b)"},
    FieldText{"b_provider", "Proveedor (lado b)", "Provider (side b)"},
    FieldText{"b_core", "Core (lado b)", "Core (side b)"},
    FieldText{"b_core_option", "Opciones del core (lado b)", "Core options (side b)"},
    FieldText{"b_core_options", "Opciones del core (lado b)", "Core options (side b)"},
    FieldText{"tolerance_hd", "Tolerancia HD", "HD tolerance"},
    FieldText{"tolerance_audio", "Tolerancia audio", "Audio tolerance"},
    FieldText{"blocking_axes", "Ejes bloqueantes", "Blocking axes"},
};

constexpr auto keys = [] {
    std::array<LauncherText, texts.size()> result{};
    for (std::size_t index = 0; index < texts.size(); ++index)
        result[index] = texts[index].key;
    return result;
}();

} // namespace

std::span<const LauncherText> all_launcher_texts() noexcept { return keys; }

std::string_view launcher_text(LauncherLanguage language, LauncherText text) noexcept {
    for (const auto &entry : texts)
        if (entry.key == text)
            return language == LauncherLanguage::english ? entry.english : entry.spanish;
    return {};
}

std::string_view field_label(LauncherLanguage language, std::string_view id_or_field) noexcept {
    for (const auto &entry : field_texts)
        if (entry.field == id_or_field)
            return language == LauncherLanguage::english ? entry.english : entry.spanish;
    return {};
}

std::string_view field_label(LauncherLanguage language, std::string_view id_or_field,
                             std::string_view fallback_description_en) noexcept {
    if (const auto found = field_label(language, id_or_field); !found.empty())
        return found;
    return fallback_description_en.empty() ? id_or_field : fallback_description_en;
}

std::string_view section_title(LauncherLanguage language, OptionCategory category) noexcept {
    const bool english = language == LauncherLanguage::english;
    switch (category) {
    case OptionCategory::rom:
        return english ? "Game" : "Juego";
    case OptionCategory::take:
        return english ? "Takes" : "Tomas";
    case OptionCategory::pack:
        return english ? "HD pack" : "Pack";
    case OptionCategory::environment:
        return english ? "Environment and conditions" : "Entorno y condiciones";
    case OptionCategory::auxiliary:
        return english ? "Auxiliary information" : "Información auxiliar";
    case OptionCategory::destination:
        return english ? "Destination and identity" : "Destino e identidad";
    case OptionCategory::presentation:
        return english ? "Presentation" : "Presentación";
    case OptionCategory::language:
        return english ? "Language" : "Idioma";
    }
    return {};
}

std::string_view source_text(LauncherLanguage language, ValueSource source) noexcept {
    const bool english = language == LauncherLanguage::english;
    switch (source) {
    case ValueSource::explicit_option:
        return english ? "selected" : "seleccionado";
    case ValueSource::play_manifest:
        return english ? "Play manifest" : "manifiesto de Play";
    case ValueSource::reference:
        return english ? "reference" : "referencia";
    case ValueSource::environment:
        return english ? "environment" : "entorno";
    case ValueSource::default_value:
        return english ? "default" : "por defecto";
    case ValueSource::generated:
        return english ? "generated" : "generado";
    }
    return {};
}

LauncherLanguage parse_launcher_language(std::string_view code) noexcept {
    return code == "en" ? LauncherLanguage::english : LauncherLanguage::spanish;
}

std::optional<std::string> format_serve_error(LauncherLanguage language,
                                              const ServeHandshakeState &state) {
    if (state.launch_allowed && state.connected) {
        return std::nullopt;
    }
    const bool english = language == LauncherLanguage::english;
    if (state.error_code == "minos_binary_missing") {
        return english ? std::string{"Minos binary (minos) was not found."}
                       : std::string{"No se encontró el binario de Minos (minos)."};
    }
    if (state.error_code == "contract_version_unsupported") {
        const std::string found = state.found_version.empty() ? "?" : state.found_version;
        const std::string expected =
            state.expected_range.first.empty()
                ? "?"
                : (state.expected_range.first + ".." + state.expected_range.second);
        if (english) {
            return "Incompatible Minos contract: Doki uses " + found + ", Minos expects " +
                   expected + ".";
        }
        return "Contrato incompatible con Minos: Doki usa " + found + ", Minos espera " + expected +
               ".";
    }
    if (!state.error_code.empty()) {
        return english ? ("Could not connect to minos serve (" + state.error_code + ").")
                       : ("No se pudo conectar con minos serve (" + state.error_code + ").");
    }
    return std::nullopt;
}

} // namespace ayther::doki
