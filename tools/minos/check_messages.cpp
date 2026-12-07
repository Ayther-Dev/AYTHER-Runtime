#include "check_messages.h"

#include <algorithm>
#include <array>

namespace ayther::minos {

namespace {

struct IssueText {
    std::string_view code;
    std::string_view spanish;
    std::string_view english;
};

// Spec 002 (RNF-7): one entry per code written in `audio_qa_error` or as a take diagnostic.
constexpr std::array issue_texts{
    // Parser.
    IssueText{"too_many_arguments", "La orden tiene demasiados argumentos.",
              "The command has too many arguments."},
    IssueText{"unknown_option", "La opción no existe.", "The option does not exist."},
    IssueText{"missing_option_value", "Falta el valor de la opción.",
              "The option is missing its value."},
    IssueText{"empty_option_value", "El valor de la opción está vacío.",
              "The option value is empty."},
    IssueText{"option_value_too_long", "El valor de la opción es demasiado largo.",
              "The option value is too long."},
    IssueText{"duplicate_option", "La opción está repetida.", "The option is repeated."},
    IssueText{"too_many_takes", "Hay más tomas de las admitidas.",
              "There are more takes than supported."},
    IssueText{"missing_required_option", "Falta una opción obligatoria.",
              "A required option is missing."},
    IssueText{"missing_required_material", "Seleccione al menos una toma o un guion de mando.",
              "Select at least one take or one pad timeline."},
    IssueText{"unsupported_language", "El idioma no es es ni en.", "The language is not es or en."},
    IssueText{"invalid_number", "El número no es válido.", "The number is not valid."},
    IssueText{"unsupported_presentation", "La presentación no es none ni visible.",
              "The presentation is not none or visible."},
    IssueText{"unsupported_at_end", "Al terminar debe ser inspect o close.",
              "At the end must be inspect or close."},
    IssueText{"unsupported_pack_mode", "El modo de pack no es hd ni original.",
              "The pack mode is not hd or original."},
    IssueText{"unsupported_shaders", "Los shaders deben ser on u off.",
              "Shaders must be on or off."},
    IssueText{"unsupported_provider", "El proveedor debe ser libretro o tessera.",
              "The provider must be libretro or tessera."},
    IssueText{"provider_conflict", "No se puede indicar --core cuando el proveedor es tessera.",
              "--core cannot be specified when provider is tessera."},
    IssueText{"invalid_unsigned_value", "El valor debe ser un entero sin signo de 32 bits.",
              "The value must be an unsigned 32-bit integer."},
    IssueText{"malformed_core_option", "La opción del core debe tener la forma clave=valor.",
              "The core option must have the form key=value."},
    IssueText{"too_many_values", "La opción se repite más veces de las admitidas.",
              "The option is repeated more times than supported."},
    // Auxiliary sources and effective values.
    IssueText{"play_manifest_unavailable", "No se puede leer el manifiesto de Play.",
              "The Play manifest cannot be read."},
    IssueText{"reference_unavailable", "No se puede leer la referencia.",
              "The reference cannot be read."},
    IssueText{"play_manifest_rom_mismatch", "El manifiesto de Play describe otra ROM.",
              "The Play manifest describes another ROM."},
    IssueText{"reference_rom_mismatch", "La referencia describe otra ROM.",
              "The reference describes another ROM."},
    IssueText{"core_unresolved", "No hay core: indíquelo o configúrelo en Play CE.",
              "There is no core: select one or configure it in Play CE."},
    IssueText{"invalid_shaders_condition", "La condición de shaders no es válida.",
              "The shaders condition is not valid."},
    // Materials.
    IssueText{"material_not_found", "El archivo no existe.", "The file does not exist."},
    IssueText{"material_is_directory", "Es una carpeta, no un archivo.",
              "It is a folder, not a file."},
    IssueText{"material_is_link", "Es un enlace; seleccione el archivo real.",
              "It is a link; select the real file."},
    IssueText{"material_not_regular", "No es un archivo normal.", "It is not a regular file."},
    IssueText{"material_in_use", "Otro programa está escribiendo el archivo.",
              "Another program is writing the file."},
    IssueText{"material_too_large", "El archivo supera el tamaño admitido.",
              "The file exceeds the supported size."},
    IssueText{"material_unreadable", "No se puede leer el archivo.", "The file cannot be read."},
    IssueText{"material_changed", "El archivo cambió después de validarlo; no se usó.",
              "The file changed after it was validated; it was not used."},
    IssueText{"material_unavailable", "El archivo dejó de estar disponible.",
              "The file is no longer available."},
    // Takes.
    IssueText{"take_empty", "La toma está vacía.", "The take is empty."},
    IssueText{"take_truncated_header", "La cabecera de la toma está incompleta.",
              "The take header is incomplete."},
    IssueText{"take_invalid_magic", "El archivo no es una toma ARP1.",
              "The file is not an ARP1 take."},
    IssueText{"take_unsupported_version",
              "La versión de la toma no está admitida por el Engine de este Runtime.",
              "The take version is not supported by this Runtime's Engine."},
    IssueText{"take_too_large", "La toma supera 64 MiB.", "The take exceeds 64 MiB."},
    IssueText{"take_truncated", "La toma está incompleta.", "The take is incomplete."},
    IssueText{"take_invalid_frame_count", "La toma debe tener de 1 a 54 000 frames.",
              "The take must have 1 to 54,000 frames."},
    IssueText{"take_empty_initial_state", "La toma no tiene estado inicial.",
              "The take has no initial state."},
    IssueText{"take_initial_state_too_large", "El estado inicial de la toma es demasiado grande.",
              "The initial state of the take is too large."},
    IssueText{"take_empty_compressed_state", "El estado comprimido de la toma está vacío.",
              "The compressed state of the take is empty."},
    IssueText{"take_initial_state_invalid",
              "El estado inicial de la toma está dañado: no se puede descomprimir entero.",
              "The initial state of the take is damaged: it cannot be decompressed whole."},
    IssueText{"take_initial_state_unreadable",
              "No hay memoria para comprobar el estado inicial de la toma.",
              "There is not enough memory to check the initial state of the take."},
    IssueText{"profile_not_in_pack", "El pack no ofrece el perfil pedido.",
              "The pack does not offer the requested profile."},
    IssueText{"take_too_long", "La toma dura más de 900 s con el timing de este core.",
              "The take lasts more than 900 s at the timing of this core."},
    IssueText{"take_game_mismatch", "La toma se grabó con otro juego.",
              "The take was recorded with another game."},
    // Pad timelines (spec 006).
    IssueText{"timeline_syntax_invalid",
              "El guion de mando tiene un error; vea la línea indicada en el diagnóstico.",
              "The pad timeline has an error; see the line named in the diagnostic."},
    IssueText{"timeline_too_long", "El guion de mando dura más de 900 s o de 54 000 frames.",
              "The pad timeline lasts more than 900 s or 54,000 frames."},
    IssueText{"timeline_empty", "El guion de mando no produce ningún frame.",
              "The pad timeline produces no frame."},
    IssueText{"timeline_state_unavailable",
              "No se puede leer el estado inicial del guion de mando (marcador).",
              "The initial state of the pad timeline (bookmark) cannot be read."},
    IssueText{"timeline_state_invalid", "El estado inicial del guion de mando está dañado.",
              "The initial state of the pad timeline is damaged."},
    IssueText{"timeline_fm_sidecar_invalid", "El archivo .fm del marcador no tiene 512 bytes.",
              "The .fm file of the bookmark is not 512 bytes long."},
    IssueText{"timeline_compile_failed",
              "El guion de mando no se pudo compilar con el timing de este core.",
              "The pad timeline could not be compiled with the timing of this core."},
    IssueText{"timeline_state_restore_failed",
              "No se pudo restaurar el estado inicial del guion de mando.",
              "The initial state of the pad timeline could not be restored."},
    IssueText{"timeline_state_version_unsupported",
              "El estado inicial del guion de mando tiene una versión o integridad no admitida.",
              "The pad timeline initial state has an unsupported version or broken integrity."},
    IssueText{"timeline_state_core_mismatch",
              "El estado inicial del guion de mando pertenece a otra familia de núcleo.",
              "The pad timeline initial state belongs to a different core family."},
    IssueText{
        "timeline_state_requires_trace",
        "El checkpoint de Tessera del guion de mando requiere traza de replay (trace_length > 0).",
        "The pad timeline Tessera checkpoint requires a replay trace (trace_length > 0)."},
    IssueText{"timeline_state_rom_mismatch",
              "El checkpoint de Tessera del guion de mando corresponde a otra ROM.",
              "The pad timeline Tessera checkpoint does not match the ROM digest."},
    IssueText{"timeline_state_build_mismatch",
              "El checkpoint de Tessera del guion de mando corresponde a otro build del núcleo.",
              "The pad timeline Tessera checkpoint does not match the core build digest."},
    IssueText{"timeline_state_config_mismatch",
              "El checkpoint de Tessera del guion de mando corresponde a otra configuración.",
              "The pad timeline Tessera checkpoint does not match the configuration digest."},
    IssueText{"take_state_version_unsupported",
              "El estado inicial de la toma tiene una versión o integridad no admitida.",
              "The take initial state has an unsupported version or broken integrity."},
    IssueText{"take_state_core_mismatch",
              "El estado inicial o la procedencia de la toma pertenece a otra familia de núcleo.",
              "The take initial state or provenance belongs to a different core family."},
    IssueText{"take_state_requires_trace",
              "El checkpoint de Tessera de la toma requiere traza de replay (trace_length > 0).",
              "The take Tessera checkpoint requires a replay trace (trace_length > 0)."},
    IssueText{"take_state_rom_mismatch",
              "El checkpoint de Tessera de la toma corresponde a otra ROM.",
              "The take Tessera checkpoint does not match the ROM digest."},
    IssueText{"take_state_build_mismatch",
              "El checkpoint de Tessera de la toma corresponde a otro build del núcleo.",
              "The take Tessera checkpoint does not match the core build digest."},
    IssueText{"take_state_config_mismatch",
              "El checkpoint de Tessera de la toma corresponde a otra configuración.",
              "The take Tessera checkpoint does not match the configuration digest."},
    // Comparison mode (spec 012 F5).
    IssueText{"compare_required", "Las opciones del lado b (--b-*) requieren activar --compare.",
              "Side b options (--b-*) require --compare."},
    IssueText{"tolerance_out_of_range",
              "La tolerancia de desfase debe ser un entero entre 0 y 600 frames.",
              "Offset tolerance must be an integer between 0 and 600 frames."},
    IssueText{
        "invalid_blocking_axes",
        "Los ejes bloqueantes deben ser una lista válida de inputs,hd,audio,video,game_state.",
        "Blocking axes must be a valid list of inputs,hd,audio,video,game_state."},
    IssueText{
        "compare_identical_sides",
        "Los lados a y b tienen la misma identidad de ejecución; cambie al menos una opción o "
        "núcleo.",
        "Sides a and b have the same execution identity; change at least one option or core."},
    IssueText{"compare_timing_mismatch",
              "Los lados a y b pertenecen a regiones de vídeo distintas.",
              "Sides a and b belong to different video regions."},
    IssueText{"provider_timing_unavailable",
              "El proveedor no informó una región o timing válidos para comparar.",
              "The provider did not report a valid video region or timing for comparison."},
    IssueText{"compare_fm_sidecar_asymmetric",
              "La sombra FM (.fm) del marcador sólo está presente en uno de los lados.",
              "The bookmark FM shadow (.fm) is present on only one side."},
    IssueText{"compare_axis_not_blockable",
              "Uno de los ejes bloqueantes no es determinista en ambos lados.",
              "One of the blocking axes is not deterministic on both sides."},
    IssueText{"timeline_unavailable", "No se puede leer el guion de mando.",
              "The pad timeline cannot be read."},
    // Core and Runtime.
    IssueText{"core_invalid", "La biblioteca no es un core libretro.",
              "The library is not a libretro core."},
    IssueText{"core_load_failed", "No se pudo cargar el core.", "The core could not be loaded."},
    IssueText{"core_platform_mismatch", "El core no admite la plataforma de la ROM.",
              "The core does not support the platform of the ROM."},
    IssueText{"core_rejects_rom", "El core no carga esta ROM.", "The core does not load this ROM."},
    IssueText{"core_timing_unknown", "El core no informa de su timing con esta ROM.",
              "The core does not report its timing with this ROM."},
    IssueText{"runtime_probe_failed", "No se pudo consultar el Runtime.",
              "The Runtime could not be queried."},
    IssueText{"runtime_rom_probe_unsupported", "El Runtime no puede sondear la ROM; actualícelo.",
              "The Runtime cannot probe the ROM; update it."},
    IssueText{"runtime_identity_unavailable", "No se pudo identificar el Runtime.",
              "The Runtime could not be identified."},
    IssueText{"runtime_missing_protocol_1_1",
              "La reproducción visible necesita un Runtime con el protocolo QA 1.1.",
              "Visible replay needs a Runtime with QA protocol 1.1."},
    IssueText{"runtime_missing_visible_replay_v1",
              "El Runtime no ofrece la reproducción visible (visible_replay_v1).",
              "The Runtime does not offer visible replay (visible_replay_v1)."},
    IssueText{"runtime_missing_inspection_v1",
              "El Runtime no ofrece la inspección (inspection_v1).",
              "The Runtime does not offer inspection (inspection_v1)."},
    IssueText{"runtime_missing_take_format_v10",
              "La toma es de la versión 10 y el Engine del Runtime no la carga (take_format_v10).",
              "The take is version 10 and the Runtime's Engine cannot load it (take_format_v10)."},
    IssueText{"runtime_missing_take_format_v11",
              "La toma es de la versión 11 y el Engine del Runtime no la carga (take_format_v11).",
              "The take is version 11 and the Runtime's Engine cannot load it (take_format_v11)."},
    IssueText{"runtime_missing_timeline_replay_v1",
              "El Runtime no ofrece guiones de mando (timeline_replay_v1).",
              "The Runtime does not offer pad timelines (timeline_replay_v1)."},
    IssueText{"runtime_missing_close_at_end_v1",
              "El Runtime no ofrece cerrar la ventana al terminar (close_at_end_v1).",
              "The Runtime does not offer closing the window at the end (close_at_end_v1)."},
    IssueText{"runtime_missing_provider_tessera",
              "El Runtime no ofrece el proveedor nativo Tessera (provider_tessera_v1).",
              "The Runtime does not offer the Tessera native provider (provider_tessera_v1)."},
    IssueText{"provider_system_unsupported",
              "El proveedor seleccionado no admite el sistema de esta ROM.",
              "The selected provider does not support this ROM's system."},
    IssueText{"pack_unsupported_for_provider", "El proveedor seleccionado no admite este pack HD.",
              "The selected provider does not support this HD pack."},
    IssueText{"provider_timing_unavailable",
              "El proveedor no pudo informar la frecuencia (fps) para esta ROM.",
              "The provider could not report the timing (fps) for this ROM."},
    IssueText{"timeline_state_missing_for_core",
              "El guion no tiene ningún estado compatible con este core.",
              "The timeline has no state entry matching this core."},
    IssueText{"runtime_protocol_incompatible",
              "La versión del protocolo del Runtime no es compatible con Minos (se esperaba 2.0).",
              "The Runtime protocol version is incompatible with Minos (expected 2.0)."},
    IssueText{"runtime_incompatible", "El Runtime no es compatible con esta comprobación.",
              "The Runtime is not compatible with this check."},
    // Pack.
    IssueText{"pack_invalid", "El pack no es válido.", "The pack is not valid."},
    IssueText{"pack_trust_unverified",
              "El pack está firmado y falta el registro de confianza para verificarlo.",
              "The pack is signed and the trust registry to verify it is missing."},
    IssueText{"pack_untrusted", "El registro de confianza no avala este pack.",
              "The trust registry does not vouch for this pack."},
    IssueText{"trust_registry_invalid",
              "El registro de confianza no existe, no se puede leer o no es válido.",
              "The trust registry is missing, cannot be read or is not valid."},
    IssueText{"pack_open_failed", "No se pudo abrir el pack.", "The pack could not be opened."},
    IssueText{"pack_catalog_invalid", "El catálogo del pack no es válido.",
              "The pack catalog is not valid."},
    IssueText{"pack_assets_unreadable", "El pack tiene recursos que no se pueden decodificar.",
              "The pack has assets that cannot be decoded."},
    IssueText{"pack_probe_unavailable", "No se pudo sondear el pack; nunca se ignora.",
              "The pack could not be probed; it is never ignored."},
    IssueText{"pack_game_mismatch", "El pack es de otro juego.", "The pack is for another game."},
    // Takes that ran or did not start.
    IssueText{"replay_evidence_complete", "La toma terminó con la evidencia completa.",
              "The take ended with complete evidence."},
    IssueText{"replay_cancelled", "La toma se canceló.", "The take was cancelled."},
    IssueText{"not_started_after_cancellation", "No se inició: la solicitud se canceló.",
              "Not started: the request was cancelled."},
    IssueText{"not_started_after_failure", "No se inició: una toma anterior falló.",
              "Not started: an earlier take failed."},
    IssueText{"evidence_reopen_failed", "La evidencia no se pudo reabrir completa.",
              "The evidence could not be reopened complete."},
    IssueText{"game_state_restore_failed", "No se pudo restaurar el estado inicial de la toma.",
              "The initial state of the take could not be restored."},
    IssueText{"recording_duration_too_long", "La toma dura más de 900 s.",
              "The take lasts more than 900 s."},
    // Request.
    IssueText{"request_id_too_long", "El identificador de la solicitud supera 256 bytes.",
              "The request identifier exceeds 256 bytes."},
    IssueText{"request_id_invalid", "El identificador de la solicitud tiene caracteres de control.",
              "The request identifier has control characters."},
    IssueText{"request_identity_conflict",
              "Ese identificador de solicitud ya se usó con otras selecciones.",
              "That request identifier was already used with other selections."},
    IssueText{"session_busy", "Otra comprobación ocupa el destino.",
              "Another check occupies the destination."},
    IssueText{"request_summary_unreadable", "No se puede leer el resumen confirmado.",
              "The confirmed summary cannot be read."},
    IssueText{"request_summary_publish_failed", "No se pudo conservar el resumen de la solicitud.",
              "The request summary could not be preserved."},
};

constexpr std::array check_messages{
    CheckMessage::invalid_invocation,
    CheckMessage::invalid_options,
    CheckMessage::missing_profile_primary_take,
    CheckMessage::output_root_unavailable,
    CheckMessage::request_ledger_unavailable,
    CheckMessage::request_ledger_inconsistent,
    CheckMessage::request_ledger_publish_failed,
    CheckMessage::request_accepted,
    CheckMessage::request_known,
    CheckMessage::request_identity_conflict,
    CheckMessage::session_busy,
    CheckMessage::invalid_request,
    CheckMessage::request_capacity_exceeded,
    CheckMessage::interrupt_handler_unavailable,
    CheckMessage::check_execution_unavailable,
    CheckMessage::technical_summary_invalid,
    CheckMessage::query_index_unavailable,
    CheckMessage::query_found,
    CheckMessage::query_not_found,
    CheckMessage::summary_complete,
    CheckMessage::summary_incomplete,
    CheckMessage::summary_cancelled,
    CheckMessage::summary_preservation_failure,
};

} // namespace

std::optional<CheckLanguage> parse_check_language(std::string_view value) noexcept {
    if (value == "es")
        return CheckLanguage::spanish;
    if (value == "en")
        return CheckLanguage::english;
    return std::nullopt;
}

std::string_view check_language_code(CheckLanguage language) noexcept {
    return language == CheckLanguage::english ? "en" : "es";
}

std::span<const CheckMessage> all_check_messages() noexcept { return check_messages; }

std::string_view check_message(CheckLanguage language, CheckMessage message) noexcept {
    const bool english = language == CheckLanguage::english;
    switch (message) {
    case CheckMessage::invalid_invocation:
        return english ? "Run the check command with its required options."
                       : "Ejecute la orden check con sus opciones obligatorias.";
    case CheckMessage::invalid_options:
        return english ? "One or more command options are invalid."
                       : "Una o más opciones de la orden no son válidas.";
    case CheckMessage::missing_profile_primary_take:
        return english ? "The profile does not define a primary recording."
                       : "El perfil no define una toma principal.";
    case CheckMessage::output_root_unavailable:
        return english ? "The evidence output directory is unavailable."
                       : "La carpeta de destino de la evidencia no está disponible.";
    case CheckMessage::request_ledger_unavailable:
        return english ? "The request record cannot be opened."
                       : "No se puede abrir el registro de solicitudes.";
    case CheckMessage::request_ledger_inconsistent:
        return english ? "The request record contains multiple active runs."
                       : "El registro de solicitudes contiene varias ejecuciones activas.";
    case CheckMessage::request_ledger_publish_failed:
        return english ? "The request could not be preserved."
                       : "No se pudo conservar la solicitud.";
    case CheckMessage::request_accepted:
        return english ? "The request was accepted." : "La solicitud fue aceptada.";
    case CheckMessage::request_known:
        return english ? "The request was already registered; this is its confirmed result."
                       : "La solicitud ya estaba registrada; este es su resultado confirmado.";
    case CheckMessage::request_identity_conflict:
        return english ? "The request identifier belongs to different selections."
                       : "El identificador de solicitud pertenece a otras selecciones.";
    case CheckMessage::session_busy:
        return english ? "Another check currently occupies the destination."
                       : "Otra comprobación ocupa el destino.";
    case CheckMessage::invalid_request:
        return english ? "The check request is invalid; see each field."
                       : "La solicitud de comprobación no es válida; vea cada campo.";
    case CheckMessage::request_capacity_exceeded:
        return english ? "The request exceeds the supported limits."
                       : "La solicitud supera los límites admitidos.";
    case CheckMessage::interrupt_handler_unavailable:
        return english ? "Controlled interruption is unavailable."
                       : "La interrupción controlada no está disponible.";
    case CheckMessage::check_execution_unavailable:
        return english ? "Check execution is not available yet."
                       : "La ejecución de la comprobación aún no está disponible.";
    case CheckMessage::technical_summary_invalid:
        return english ? "A valid technical summary could not be produced."
                       : "No se pudo generar un resumen técnico válido.";
    case CheckMessage::query_index_unavailable:
        return english ? "The evidence query index is unavailable."
                       : "El índice de consulta de evidencia no está disponible.";
    case CheckMessage::query_found:
        return english ? "Recorded routes from the event to audio were found."
                       : "Se encontraron recorridos registrados del evento al audio.";
    case CheckMessage::query_not_found:
        return english ? "No recorded route from the event to audio was found."
                       : "No se encontró un recorrido registrado del evento al audio.";
    case CheckMessage::summary_complete:
        return english ? "Every take ended naturally with complete evidence. This is not a "
                         "visual evaluation."
                       : "Todas las tomas terminaron de forma natural con la evidencia completa. "
                         "No es una evaluación visual.";
    case CheckMessage::summary_incomplete:
        return english ? "Some take failed, did not start or kept incomplete evidence."
                       : "Alguna toma falló, no se inició o tiene la evidencia incompleta.";
    case CheckMessage::summary_cancelled:
        return english ? "The request was cancelled; the pending takes did not start."
                       : "La solicitud se canceló; las tomas pendientes no se iniciaron.";
    case CheckMessage::summary_preservation_failure:
        return english ? "The minimum evidence could not be preserved."
                       : "No se pudo conservar la evidencia mínima.";
    }
    return english ? "The check could not continue." : "La comprobación no pudo continuar.";
}

std::optional<std::string_view> check_issue_message(CheckLanguage language,
                                                    std::string_view code) noexcept {
    const auto found = std::find_if(issue_texts.begin(), issue_texts.end(),
                                    [code](const IssueText &text) { return text.code == code; });
    if (found == issue_texts.end())
        return std::nullopt;
    return language == CheckLanguage::english ? found->english : found->spanish;
}

} // namespace ayther::minos
