#include "runtime_application.h"
#include "file_reservation.h"
#include "runtime_config.h"
#include <SDL3/SDL.h>
#include <SDL3/SDL_vulkan.h>
#include <algorithm>
#include <cctype>
#include <chrono>
#include <cinttypes>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib> // std::abort (--crash-test)
#include <ctime>
#include <filesystem>
#include <fstream>
#include <ios>
#include <iterator>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <system_error>
#include <unordered_map>
#include <utility>
#include <vector>
#ifdef AYTHER_RUNTIME_QA
#include "qa_runtime_session.h"
#endif
#include "capture.h" // #300: captura comparativa sincronizada
#include "capture_service.h"
#include "diagnostics.h"    // #302: asistente de diagnostico
#include "game_input.h"     // SDL keyboard/gamepad → RetroPad bitfield (M3)
#include "input_map.h"      // Play --input-map → startup-resolved SDL bindings
#include "output_profile.h" // #296: perfiles de salida (CRT/LCD/pixel)
#include "pack_layers.h"    // #561: el stack de Acetatos del pack
#include "pack_probe.h"
#include "pad_timeline.h"   // --input-script: el guion de mando del replay QA
#include "player_config.h"  // #299: lo que el panel ajusta y se recuerda
#include "player_overlay.h" // in-game pause menu + HD↔Original toggle (M4)
#include "presentation_controller.h"
#include "qa_capabilities.h"
#include "qa_provider_probe.h"
#include "runtime_options.h"
#ifdef AYTHER_ENABLE_TESSERA_NATIVE
#include "native_runtime.h"
#endif
#include "native_session_config.h"
#include "save_state_store.h"
#include "session_controller.h"
#include "sonic_telemetry.h" // Runtime-owned game-specific diagnostics
#include "status_emitter.h"
#include "trust_registry.h"
#include "version_info.h"              // Runtime build version + linked Engine version
#include "vulkan_backend/aspect_fit.h" // 4:3 canvas fit (pillarbox, no stretch)
#include "vulkan_backend/vk_context.h"
#include "vulkan_backend/vk_postprocess.h" // CRT presentation pass (samples the offscreen)
#include "vulkan_backend/vk_present.h"
#include "vulkan_backend/vk_swapchain.h"
#include <ayther/ayther_renderer.h> // the motor's HD render layer (R3.1)
#include <ayther/ayther_session.h>  // the motor facade (R2.3) — replaces direct host/audio
#include <ayther/engine/capabilities.hpp>
#include <ayther/engine/core_probe.hpp> // MIG-022: sondeo RAII publico del Engine
#include <ayther/engine/pack.hpp>
// (vk_postprocess + the HD-tile cache + emu texture moved into the renderer;
//  capture.cpp owns Runtime's private stb PNG-writer implementation.)

// ---------------------------------------------------------------------------
// TileTexCache + the emu-frame texture + the HD render pipeline now live in the
// motor's AytherRenderer (engine/). main.cpp just drives renderer.render() and
// blits the offscreen result to the swapchain.
// ---------------------------------------------------------------------------

namespace {

class SdlLifetime final {
  public:
    SdlLifetime() = default;
    ~SdlLifetime() { SDL_Quit(); }
    SdlLifetime(const SdlLifetime &) = delete;
    SdlLifetime &operator=(const SdlLifetime &) = delete;
};

class SdlWindowOwner final {
  public:
    explicit SdlWindowOwner(SDL_Window *window) noexcept : window_(window) {}
    ~SdlWindowOwner() {
        if (window_ != nullptr) {
            SDL_DestroyWindow(window_);
        }
    }
    SdlWindowOwner(const SdlWindowOwner &) = delete;
    SdlWindowOwner &operator=(const SdlWindowOwner &) = delete;

  private:
    SDL_Window *window_{};
};

// Spec 002 (contracts.md C5, «Sondeo del core con la ROM»): opens core and ROM in a
// session without stepping any frame, reads the timing the replay will use and unloads
// the game when the session is destroyed. The ROM gets the same patch and core options
// as a launch, so the timing is the one of the replay.
ayther::runtime::ProbeGameStatus probe_game(const ayther::runtime::RuntimeOptions &options) {
    ayther::runtime::ProbeGameStatus game;
    ayther::AytherSession::Config config;
    config.core_path = options.probe_core;
    config.rom_path = options.probe_rom;
    config.enable_audio = false;
    config.derive_core_pack = false;
    config.core_options = options.core_options;
    config.patch_path = options.patch_path;
    auto created = ayther::AytherSession::create(config);
    if (!created) {
        game.message = created.error.message;
        return game;
    }
    const auto &session = *created;
    game.loaded = true;
    game.timing_fps = session->timing_fps();
    const auto system = session->system_info();
    if (system.ok && system.viewport_w != 0U && system.viewport_h != 0U) {
        game.geometry_known = true;
        game.geometry_width = system.viewport_w;
        game.geometry_height = system.viewport_h;
    }
    return game;
}

} // namespace

int ayther::runtime::run_runtime(const int argc, char *argv[]) {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    std::setvbuf(stderr, nullptr, _IONBF, 0);

    ayther::runtime::StatusEmitter status_emitter{*stdout};
    const auto emit_status = [&status_emitter](const ayther::runtime::StatusEvent &event) {
        if (!status_emitter.emit(event)) {
            std::fprintf(stderr, "[status] no se pudo emitir el evento\n");
        }
    };

    const std::string version_report = ayther::runtime::version_report();
    std::fprintf(stdout, "[main] %s\n", version_report.c_str());

    auto parsed_options = ayther::runtime::RuntimeOptions::parse(argc, argv);
    if (const auto *error = parsed_options.error()) {
        const std::string diagnostic = ayther::runtime::describe(*error);
        std::fprintf(stderr, "[ayther_runtime] %s\n", diagnostic.c_str());
        emit_status(ayther::runtime::WarningStatus{
            error->code == ayther::runtime::RuntimeOptionErrorCode::provider_conflict
                ? ayther::runtime::RuntimeErrorCode::args_provider_conflict
                : ayther::runtime::RuntimeErrorCode::cli_invalid_argument,
            diagnostic});
        return ayther::runtime::runtime_cli_error_exit_code;
    }
    ayther::runtime::RuntimeOptions options = std::move(*parsed_options.options());

    // Spec 008 (RF-5.3, TP-304.2): --provider tessera runs the same session,
    // window, input, overlay, shaders, hd_compose and capture as libretro. The
    // direct NativeEmulation driver stays as the QA mode, selected by its own
    // flags (--native-trace and the other --native-* options).
    const bool native_qa_mode =
        options.provider == "tessera" &&
        (!options.native_trace_path.empty() || options.native_visible || options.native_gpu_probe ||
         options.native_audio_device || options.native_input_mask != 0 ||
         options.native_deactivate_at != 0 || options.native_reactivate_at != 0);
    if (native_qa_mode) {
#ifdef AYTHER_ENABLE_TESSERA_NATIVE
        return ayther::runtime::run_native_runtime(options);
#else
        std::fprintf(stderr,
                     "[ayther_runtime] El proveedor Tessera no está incluido en este paquete.\n");
        return ayther::runtime::runtime_cli_error_exit_code;
#endif
    }

    if (options.qa_capabilities) {
        const std::string report = ayther::runtime::qa_capabilities_report();
        std::fprintf(stdout, "%s%s\n", ayther::runtime::qa_capabilities_marker, report.c_str());
        return 0;
    }
    if (options.qa_probe_provider) {
        return ayther::runtime::run_qa_provider_probe(options);
    }

    // #627 — el cronometro del arranque. Entre apretar «Jugar» y ver el juego
    // pasaban MINUTOS y no habia forma de saber en cual de los diez tramos: la
    // sesion imprime lo que hizo, no cuanto tardo. Con esto, el log de una
    // sesion lenta dice donde se fue el tiempo — que es la unica manera de
    // arreglarlo en la maquina de otro.
    const auto startup_begin_time = std::chrono::steady_clock::now();
    const auto log_startup_milestone = [startup_begin_time](const char *milestone) {
        const auto elapsed_ms = std::chrono::duration_cast<std::chrono::milliseconds>(
                                    std::chrono::steady_clock::now() - startup_begin_time)
                                    .count();
        std::fprintf(stdout, "[tiempo] %6lld ms  %s\n", static_cast<long long>(elapsed_ms),
                     milestone);
    };

    // Resolve Runtime-owned storage before core probing or SDL initialization.
    // Engine authoring configuration is intentionally outside this process.
    const ayther::runtime::RuntimePaths runtime_paths = ayther::runtime::RuntimePaths::discover();
    std::fprintf(stdout, "[Config] Runtime data: %s\n",
                 runtime_paths.user_data_directory().string().c_str());

    // SDL se inicializa DESPUES de leer los argumentos (mas abajo, junto a la
    // ventana). Estaba aca arriba, y eso le cobraba a `--probe-core` y a
    // `--help` una inicializacion de video + audio + gamepad que no usan: el
    // sondeo de un core solo hace LoadLibrary y lee dos simbolos. En una sesion
    // no interactiva —o con un driver de audio o video que enumera despacio—
    // ese init tarda MINUTOS, y Play sondea el core en el paso 4 de su wizard:
    // el launcher quedaba congelado eligiendo un archivo que ni siquiera hacia
    // falta abrir con SDL.

    // -----------------------------------------------------------------------
    // Headless host: configuration comes from the command line. The Rust Ayther
    // Play launcher (M5) spawns us with these flags; for dev you pass them
    // directly. There is no GUI launcher here — that is the launcher's job.
    //   ayther_runtime --core <libretro.dll> --rom <rom> [--pack <ay>] [--patch <ips/bps>]
    //                  [--profile <id>]
    // Back-compat: `ayther_runtime <core> <rom>` (positional) still works.
    // -----------------------------------------------------------------------
    if (options.qa_session) {
#ifdef AYTHER_RUNTIME_QA
        return ayther::runtime::run_audio_qa_session(options);
#else
        std::fprintf(stdout, "AYTHER_QA_SESSION {\"schema\":\"1.0\","
                             "\"status\":\"unavailable\","
                             "\"reason\":\"qa.engine_contract_unavailable\"}\n");
        return 65;
#endif
    }

    // Spec 002 (contracts.md C5, «Sondeo de pack del Runtime»): QA build only. One
    // AYTHER_PACK_PROBE line; 0 when the pack can be used, 66 with the reason otherwise.
    if (!options.probe_pack.empty()) {
#ifdef AYTHER_RUNTIME_QA
        const auto report =
            ayther::runtime::probe_pack(options.probe_pack, options.trust_registry_path);
        std::fputs(ayther::runtime::format_pack_probe_line(report).c_str(), stdout);
        return ayther::runtime::pack_probe_exit_code(report);
#else
        std::fprintf(stdout, "AYTHER_PACK_PROBE {\"schema\":\"1.0\","
                             "\"status\":\"unavailable\","
                             "\"reason\":\"qa.engine_contract_unavailable\"}\n");
        return 65;
#endif
    }

    if (options.play_protocol_version &&
        ayther::runtime::status_protocol_compatibility(*options.play_protocol_version) !=
            ayther::runtime::StatusProtocolCompatibility::compatible) {
        const bool play_is_newer =
            *options.play_protocol_version > ayther::runtime::status_protocol_version;
        emit_status(ayther::runtime::WarningStatus{
            ayther::runtime::RuntimeErrorCode::protocol_incompatible,
            play_is_newer ? "Play requiere una version de protocolo mas nueva"
                          : "Play anuncio una version de protocolo no soportada"});
        return ayther::runtime::exit_code(ayther::runtime::RuntimeExitCode::protocol_incompatible);
    }

    // Keep the established names below while the CLI contract and conversion
    // live in the independently testable RuntimeOptions boundary.
    const auto &core_path_str = options.core_path;
    const auto &rom_path_str = options.rom_path;
    const auto &pack_path_arg = options.pack_path;
    const auto &patch_path_arg = options.patch_path;
    const auto &profile_arg = options.profile;
    const auto &saves_dir_arg = options.saves_directory;
    const auto &rom_crc32_arg = options.rom_crc32;
    const auto &load_state_arg = options.load_state;
    const auto &input_map_path = options.input_map_path;
    const auto &core_opts_arg = options.core_options;
    const auto &subsystems_arg = options.subsystems;
    const auto &mute_buses_arg = options.mute_buses;
    const auto &shaders_arg = options.shaders;
    const auto &output_arg = options.output;
    const std::uint64_t frames_limit = options.frames_limit;
    const auto &capture_at = options.capture_at;
    const bool crash_test = options.crash_test;
    const auto &probe_core = options.probe_core;
    const auto &manifest_path = options.manifest_path;
    const bool hd_compose = options.hd_compose;
    const ayther::runtime::RuntimeConfig runtime_config(runtime_paths,
                                                        std::filesystem::path{saves_dir_arg});
    const ayther::runtime::SaveStateStore save_state_store;
    const ayther::runtime::CaptureService capture_service;
    // #230 EM-7.4: el parche del usuario. Deja de ser un `(void)`: se aplica
    // al buffer de la ROM en `RetroRunner::load_rom`, nunca al archivo.

    // -----------------------------------------------------------------------
    // --probe-core (PLAY-EP01.2, #589): decir QUE es este archivo y salir.
    //
    // Play no puede hacerlo por su cuenta: cargar un core libretro es cargar
    // codigo GPL en su proceso, que es justo la frontera que el ecosistema no
    // cruza (spec de producto de Play, §7). Asi que lo carga QUIEN ya lo carga
    // —este proceso—, publica el resultado por el mismo canal de estado que
    // el resto del ciclo de vida, y se va. Si el archivo no es un core o es de
    // otra arquitectura, el que muere es este proceso desechable y Play se
    // entera por el codigo de salida, en vez de llevarse el launcher puesto.
    // -----------------------------------------------------------------------
    // Spec 008 (RF-9.3, TP-304.5): contrato de sonda v2. El veredicto, la
    // linea y el codigo de salida (0 ok, 2 archivo/arquitectura, 3 no es core,
    // 4 ABI o capacidades) son los del Engine; el Runtime solo AGREGA los
    // metadatos Libretro y la sonda de ROM que Play y audio_qa leen.
    if (!probe_core.empty()) {
        const ayther::engine::ProbeReport report = ayther::engine::probe_core_v2(probe_core);
        if (!report.ok() && !report.message.empty())
            std::fprintf(stderr, "[core-probe] %s\n", report.message.c_str());
        ayther::runtime::ProbeReportStatus probe_status;
        probe_status.report_json = report.serialize();
        probe_status.loaded = report.loaded;
        if (report.loaded) {
            // Runtime copia el modelo publico del Engine a su evento tipado; no
            // interpreta ni conserva punteros Libretro prestados.
            if (auto probed = ayther::engine::probe_core(probe_core)) {
                const ayther::engine::CoreInfo &info = probed->info();
                probe_status.has_libretro_info = true;
                probe_status.valid_extensions = info.valid_extensions;
                probe_status.need_fullpath = info.need_fullpath;
                probe_status.block_extract = info.block_extract;
            }
            // Spec 002: con --probe-rom el core tambien carga la ROM, sin
            // ejecutar ningun frame, y el evento dice si la cargo y con que timing.
            if (!options.probe_rom.empty())
                probe_status.game = probe_game(options);
        }
        emit_status(probe_status);
        return ayther::engine::verdict_exit_code(report.verdict);
    }

    const bool tessera_provider = options.provider == "tessera";
    if (rom_path_str.empty() || (!tessera_provider && core_path_str.empty())) {
        emit_status(ayther::runtime::WarningStatus{
            ayther::runtime::RuntimeErrorCode::cli_invalid_argument,
            tessera_provider ? "falta --rom" : "faltan --core y/o --rom"});
        std::fprintf(stderr,
                     "ayther_runtime — the Ayther game-session host (spawned by Ayther Play).\n"
                     "Usage: ayther_runtime --core <libretro.dll> --rom <rom>\n"
                     "       ayther_runtime --provider tessera --rom <rom>\n"
                     "         [--provider libretro|tessera]  (tessera: sin --core)\n"
                     "         [--pack <ay>] [--patch <ips/bps>] [--profile <id>]\n"
                     "         [--subsystems <mask>] [--mute-buses <mask>] [--output <id>]\n"
                     "         [--core-option key=value]... [--no-shaders|--shaders]\n"
                     "         [--manifest <launch.toml>] [--saves-dir <dir>]\n"
                     "         [--input-map <controls.toml>]\n"
                     "         [--input-script <guion.txt>] [--frame-log <frames.csv>]\n"
                     "         [--trust-registry <file.toml>]\n"
                     "         [--accent-color <#RRGGBB>] [--accent-text <#RRGGBB>]\n"
                     "         [--title <texto>] [--exit-button-text <texto>]\n"
                     "         (dialogo de pausa)\n"
                     "         [--rom-crc32 <hex>] [--load-state <estado.bin>]\n"
                     "         [--rom-revision <token>] [--pack-revision <token>]\n"
                     "         [--play-protocol-version <N>]\n"
                     "         [--frames N] [--capture-at N[,M...]] [--crash-test]\n"
                     "         [--hd-compose]  (retirado en #345: se acepta y avisa)\n"
                     "       ayther_runtime --probe-core <libretro.dll> [--probe-rom <rom>]\n"
                     "         Sondea el core y emite un evento probe. Con --probe-rom\n"
                     "         carga ademas la ROM, sin ejecutar ningun frame.\n");
        return ayther::runtime::runtime_cli_error_exit_code;
    }

    // Spec 008 (TP-304.2): the Tessera configuration is built before SDL, so a
    // ROM of another system or an Engine without Tessera ends here.
    ayther::engine::NativeConfig native_config;
    if (tessera_provider) {
        std::vector<std::uint8_t> rom_bytes;
        {
            std::ifstream rom_file(rom_path_str, std::ios::binary);
            rom_bytes.assign(std::istreambuf_iterator<char>{rom_file},
                             std::istreambuf_iterator<char>{});
            if (!rom_file.good() && !rom_file.eof())
                rom_bytes.clear();
        }
        auto prepared = ayther::runtime::megadrive_session_config(
            std::move(rom_bytes), {}, ayther::runtime::infer_native_system_override(rom_path_str));
        if (!prepared.ok) {
            const bool unsupported = prepared.reason == "core.unsupported_system";
            std::fprintf(stderr, "[ayther_runtime] %s\n", prepared.message.c_str());
            emit_status(ayther::runtime::WarningStatus{
                unsupported ? ayther::runtime::RuntimeErrorCode::core_unsupported_system
                            : ayther::runtime::RuntimeErrorCode::core_load_failed,
                prepared.message});
            return ayther::runtime::exit_code(
                unsupported ? ayther::runtime::RuntimeExitCode::invalid_core
                            : ayther::runtime::RuntimeExitCode::core_load_failed);
        }
        native_config = std::move(prepared.config);
    }

    std::unique_ptr<ayther::runtime::FileReservation> rom_reservation;
    std::unique_ptr<ayther::runtime::FileReservation> pack_reservation;
    if (!options.rom_revision.empty() || !options.pack_revision.empty()) {
        try {
            rom_reservation = std::make_unique<ayther::runtime::FileReservation>(
                rom_path_str, options.rom_revision);
            pack_reservation = std::make_unique<ayther::runtime::FileReservation>(
                pack_path_arg, options.pack_revision);
        } catch (const std::exception &error) {
            emit_status(ayther::runtime::WarningStatus{
                ayther::runtime::RuntimeErrorCode::reservation_failed, error.what()});
            return ayther::runtime::exit_code(ayther::runtime::RuntimeExitCode::io_failure);
        }
        std::fprintf(stdout, "AYTHER_RESERVATION 1\n");
        std::fflush(stdout);
    }
    const auto trust_registry =
        ayther::runtime::resolve_trust_registry(options.trust_registry_path);
    if (!trust_registry) {
        std::fprintf(stderr, "[pack] %s\n", trust_registry.diagnostic.c_str());
        emit_status(ayther::runtime::WarningStatus{
            ayther::runtime::RuntimeErrorCode::trust_registry_invalid, trust_registry.diagnostic});
        return ayther::runtime::exit_code(ayther::runtime::RuntimeExitCode::configuration_invalid);
    }
    // Trusted inspection delegates signature, time, revocation, game scope and
    // integrity verification to Engine. Never turn an explicit failed pack into
    // a successful original-ROM launch. This also catches missing files before SDL.
    if (!pack_path_arg.empty()) {
        const auto inspected = ayther::engine::inspect_pack(pack_path_arg, trust_registry.path);
        if (!inspected) {
            const auto diagnostic =
                "cannot open pack '" + pack_path_arg + "': " + inspected.error.message +
                (trust_registry.path.empty()
                     ? " (Engine authoring policy)"
                     : " (Engine trust registry: '" + trust_registry.path + "')");
            std::fprintf(stderr, "[pack] %s\n", diagnostic.c_str());
            emit_status(ayther::runtime::WarningStatus{
                ayther::runtime::RuntimeErrorCode::pack_open_failed, diagnostic});
            return ayther::runtime::exit_code(ayther::runtime::RuntimeExitCode::pack_open_failed);
        }
    }

    ayther::InputMap input_map = ayther::InputMap::defaults();
    if (!input_map_path.empty()) {
        auto loaded_input_map = ayther::load_input_map(input_map_path);
        if (const auto *error = loaded_input_map.error()) {
            const std::string diagnostic = ayther::describe(*error);
            std::fprintf(stderr, "[ayther_runtime] %s\n", diagnostic.c_str());
            emit_status(ayther::runtime::WarningStatus{
                ayther::runtime::RuntimeErrorCode::input_map_invalid, diagnostic});
            return ayther::runtime::exit_code(
                ayther::runtime::RuntimeExitCode::configuration_invalid);
        }
        input_map = std::move(*loaded_input_map.map());
        std::fprintf(stdout, "[input] loaded map: %s\n", input_map_path.c_str());
    }

    // -----------------------------------------------------------------------
    // SDL3 init — video, gamepad y audio de la sesion. Recien aca: los caminos
    // que salen antes (`--probe-core`, el uso) no tocan SDL.
    // -----------------------------------------------------------------------
    log_startup_milestone("argumentos leidos");
    if (!SDL_Init(SDL_INIT_VIDEO)) {
        std::fprintf(stderr, "SDL_Init(video) failed: %s\n", SDL_GetError());
        return 1;
    }
    SdlLifetime sdl_lifetime;
    log_startup_milestone("SDL video");
    if (!SDL_Init(SDL_INIT_GAMEPAD)) {
        std::fprintf(stderr, "SDL_Init(gamepad) failed: %s\n", SDL_GetError());
        return 1;
    }
    log_startup_milestone("SDL gamepad");
    if (!SDL_Init(SDL_INIT_AUDIO)) {
        const std::string cause = SDL_GetError();
        std::fprintf(stderr, "SDL_Init(audio) failed: %s\n", cause.c_str());
        const auto now = std::chrono::steady_clock::now().time_since_epoch();
        emit_status(ayther::runtime::AudioWarningStatus{
            ayther::runtime::AudioDiagnosticAggregate{
                ayther::runtime::AudioDiagnostic{
                    ayther::runtime::AudioDiagnosticCode::output_failure, "output:default",
                    "main-output", cause, std::string{ayther::runtime::runtime_version},
                    ayther::runtime::linked_engine_version(),
                    static_cast<std::uint64_t>(
                        std::chrono::duration_cast<std::chrono::nanoseconds>(now).count())},
                1U, 0U},
            "No se pudo inicializar el dispositivo de audio."});
        return 1;
    }
    log_startup_milestone("SDL audio");

    // La sesion abre a PANTALLA COMPLETA (#627). Es un reproductor de juegos
    // que se usa desde el sillon: una ventana de 1280x720 en una esquina del
    // escritorio es la pantalla de un emulador, no la de una consola. En SDL3
    // `SDL_WINDOW_FULLSCREEN` sin modo pedido es el fullscreen «de escritorio»
    // —sin cambio de modo de video, sin parpadeo al entrar y salir—, que es el
    // que no pelea con el compositor cuando Play vuelve a estar adelante.
    //
    // Sigue siendo RESIZABLE: al salir de pantalla completa (Alt+Enter del
    // gestor de ventanas) la ventana tiene que poder acomodarse.
    const std::string vulkan_window_title = ayther::runtime::window_title("Vulkan Passthrough");
    SDL_Window *window =
        SDL_CreateWindow(vulkan_window_title.c_str(), 1280, 720,
                         SDL_WINDOW_VULKAN | SDL_WINDOW_RESIZABLE | SDL_WINDOW_FULLSCREEN);
    const bool vulkan_window = (window != nullptr);
    log_startup_milestone("ventana");

    if (!vulkan_window) {
        std::fprintf(stdout,
                     "[main] SDL_WINDOW_VULKAN unavailable (%s) — falling back to headless\n",
                     SDL_GetError());
        const std::string headless_window_title =
            ayther::runtime::window_title("Headless fallback");
        window = SDL_CreateWindow(headless_window_title.c_str(), 1280, 720,
                                  SDL_WINDOW_RESIZABLE | SDL_WINDOW_FULLSCREEN);
        if (!window) {
            std::fprintf(stderr, "SDL_CreateWindow failed: %s\n", SDL_GetError());
            return 1;
        }
    }
    SdlWindowOwner window_owner{window};
    const char *const base_path = SDL_GetBasePath();
    const std::filesystem::path shader_directory =
        (base_path != nullptr ? std::filesystem::path{base_path}
                              : std::filesystem::current_path()) /
        "shaders";
    const std::string shader_directory_string = shader_directory.generic_string() + "/";

    // -----------------------------------------------------------------------
    // Rust ayther_core sanity check
    // -----------------------------------------------------------------------
    std::fprintf(stdout, "[main] ayther_core version: %u\n", ayther::engine::core_abi_revision());

    // -----------------------------------------------------------------------
    // Vulkan context
    // -----------------------------------------------------------------------
    ayther::runtime::PresentationController presentation;
    VkContext &vulkan = presentation.context();
    VkSwapchain &swapchain = presentation.swapchain();
    VkPostProcess &postprocess = presentation.postprocess();
    ayther::PlayerOverlay &overlay = presentation.overlay();
    const bool has_vulkan = vulkan_window && vulkan.init(window);
    log_startup_milestone("Vulkan");
    if (!has_vulkan) {
        std::fprintf(stdout, "[main] Vulkan context not available — running in Phase 1/2 mode\n");
        emit_status(ayther::runtime::WarningStatus{
            ayther::runtime::RuntimeErrorCode::vulkan_unavailable,
            "Vulkan no esta disponible; se continua sin presentacion GPU"});
    }

    // -----------------------------------------------------------------------
    // Swapchain + texture
    // -----------------------------------------------------------------------
    // Genesis framebuffer max size: 320×240 (Mode 5) — used by the sprite overlay.
    static constexpr uint32_t kEmuW = 320, kEmuH = 240;
    bool swap_ok = false;
    if (has_vulkan) {
        int win_w = 1280, win_h = 720;
        SDL_GetWindowSizeInPixels(window, &win_w, &win_h);
        swap_ok =
            swapchain.init(vulkan, static_cast<uint32_t>(win_w), static_cast<uint32_t>(win_h));
        if (!swap_ok) {
            std::fprintf(stderr, "[main] Swapchain init failed — headless fallback\n");
            emit_status(ayther::runtime::WarningStatus{
                ayther::runtime::RuntimeErrorCode::vulkan_initialization_failed,
                "fallo la inicializacion del swapchain"});
        }
    }

    // -----------------------------------------------------------------------
    // The motor — one AytherSession owns the emulator host + tile/sprite/audio
    // hashing + substitution + Lua script + HD pack + audio output, all behind
    // RAII. Replaces the ~9 hand-wired ayther_core handles + the inline video/
    // audio callbacks the player used to manage here (R2.3).
    // -----------------------------------------------------------------------

    // HD pack path — explicit --pack (the launcher passes it), else the dev
    // convention "<core stem>.ay" next to the core DLL (legacy .ae fallback,
    // pre-rebrand). Kept here because the Runtime-owned reload policy and its
    // typed watcher share the exact path.
    std::string pack_path = pack_path_arg;
    if (pack_path.empty() && !core_path_str.empty()) {
        const auto dot = core_path_str.rfind('.');
        const auto stem = (dot != std::string::npos) ? core_path_str.substr(0, dot) : core_path_str;
        pack_path = stem + ".ay";
        if (!std::filesystem::exists(pack_path) && std::filesystem::exists(stem + ".ae"))
            pack_path = stem + ".ae";
    }

    // #295: validar el pack ANTES de armar la sesión.
    //
    // Explicit requests are mandatory; only convention-discovered packs may
    // fall back to original mode after a diagnostic.
    //
    // Las advertencias se imprimen y se sigue: son degradación opcional (un
    // subsistema que este build no conoce, un core distinto del que lo horneó).
    bool pack_rejected = false;
    if (!pack_path.empty() && std::filesystem::exists(pack_path)) {
        ayther::engine::PackValidationContext validation_context;
        // The session does not exist yet, so platform/core/ROM remain unknown
        // and the validator reports them as unverified.
#ifdef NDEBUG
        validation_context.release_build = true;
#endif
        const auto validation = ayther::engine::validate_pack(pack_path, validation_context);
        if (!validation) {
            std::fprintf(stderr, "[pack] validation failed: %s\n",
                         validation.error.message.c_str());
            pack_path.clear();
            pack_rejected = true;
        } else {
            for (const auto &finding : validation->findings) {
                const bool is_error = finding.is_error();
                std::fprintf(
                    is_error ? stderr : stdout, "[pack] %s [%s] %s\n", is_error ? "ERROR" : "aviso",
                    finding.code.empty() ? "?" : finding.code.c_str(), finding.message.c_str());
            }
            if (validation->has_errors()) {
                std::fprintf(stderr, "[pack] el pack NO se carga por lo de arriba\n");
                pack_path.clear();
                pack_rejected = true;
            }
        }
    }

    if (pack_rejected) {
        if (!pack_path_arg.empty()) {
            emit_status(
                ayther::runtime::WarningStatus{ayther::runtime::RuntimeErrorCode::pack_open_failed,
                                               "el pack solicitado fue rechazado por validacion"});
            return ayther::runtime::exit_code(ayther::runtime::RuntimeExitCode::pack_open_failed);
        }
        emit_status(ayther::runtime::WarningStatus{
            ayther::runtime::RuntimeErrorCode::pack_rejected,
            "el pack fue rechazado; la sesion continua en modo original"});
    }

    ayther::AytherSession::Config scfg;
    scfg.core_path = core_path_str;
    // Tessera receives the ROM bytes inside native_config; the Engine rejects
    // a ROM path with that provider (it has no libretro loader to give it to).
    if (!tessera_provider)
        scfg.rom_path = rom_path_str;
    if (tessera_provider) {
        scfg.provider = ayther::EmulationProvider::tessera_native;
        scfg.native_config = std::move(native_config);
    }
    scfg.pack_path = pack_path;                // explicit → watcher shares this exact path
    scfg.trust_registry = trust_registry.path; // Engine retains it for reload_pack().
    scfg.enable_audio = true;
    // Si la validación descartó el pack, NO buscar otro por convención. Sin
    // esto, rechazar un pack incompatible caía en el `<core>.ay` de al lado y
    // la sesión arrancaba con un pack DISTINTO del que el usuario pidió, sin
    // decirlo — medido: `has_pack=1` después de un rechazo. Es peor que no
    // cargar ninguno, porque parece que el rechazo no pasó.
    if (pack_rejected)
        scfg.derive_core_pack = false;
    // EM-7.1: las opciones del core van en el Config y no en un setter porque
    // el core las lee UNA VEZ, al inicializar. Aplicarlas despues compilaria y
    // no haria nada.
    scfg.core_options = core_opts_arg;
    scfg.patch_path = patch_path_arg; // #230 EM-7.4

    auto sess_r = ayther::AytherSession::create(scfg);
    if (!sess_r) {
        std::fprintf(stderr, "[main] AytherSession::create failed: %s\n",
                     sess_r.error.message.c_str());
        emit_status(ayther::runtime::WarningStatus{
            ayther::runtime::RuntimeErrorCode::core_load_failed, sess_r.error.message});
        return 1;
    }
    ayther::runtime::SessionController sess{std::move(*sess_r)};
    // Engine rc.6 create() may succeed even when its internal set_pack fails.
    // Check activation before emitting ready or advancing any ROM frame.
    if (!pack_path_arg.empty() && !sess->has_pack()) {
        emit_status(ayther::runtime::WarningStatus{
            ayther::runtime::RuntimeErrorCode::pack_open_failed,
            "Engine no activo el pack solicitado; la sesion se cancela"});
        return ayther::runtime::exit_code(ayther::runtime::RuntimeExitCode::pack_open_failed);
    }
    // Spec 008 (RF-4.1): a state written by another emulator generation would
    // restore garbage. The session does not start; Play offers to start
    // without the state (exit 65, state.generation_mismatch).
    std::optional<ayther::runtime::SaveStateLoadResult> loaded_state;
    if (!load_state_arg.empty()) {
        loaded_state = save_state_store.load(load_state_arg);
        const auto &session_generation = sess->emulation_generation();
        if (loaded_state->loaded() && !session_generation.id.empty() &&
            (loaded_state->generation.emulator_id != session_generation.id ||
             loaded_state->generation.determinism_contract !=
                 session_generation.determinism_contract)) {
            const std::string diagnostic =
                "el guardado es de " + loaded_state->generation.emulator_id + " / " +
                std::to_string(loaded_state->generation.determinism_contract) +
                " y la sesion corre " + session_generation.id + " / " +
                std::to_string(session_generation.determinism_contract);
            std::fprintf(stderr, "[main] %s\n", diagnostic.c_str());
            emit_status(ayther::runtime::WarningStatus{
                ayther::runtime::RuntimeErrorCode::state_generation_mismatch, diagnostic});
            return ayther::runtime::exit_code(
                ayther::runtime::RuntimeExitCode::protocol_incompatible);
        }
    }
    sess->enable_rewind(true, 10); // R6: 10 s rewind window (Backspace to rewind)

    // #293: el perfil pedido. Sin `--profile`, el pack ya arrancó en el suyo
    // (lo aplica `set_pack`), así que acá sólo hay que atender el caso de que
    // se haya pedido uno.
    //
    // Un id que no existe NO se aproxima ni se ignora en silencio: se avisa y
    // se sigue con el predeterminado. Arrancar en otra cosa sin decirlo haría
    // que el usuario juzgara la remasterización por un perfil que no eligió.
    if (!profile_arg.empty()) {
        if (!sess->set_profile(profile_arg)) {
            std::fprintf(stderr,
                         "[main] el pack no tiene el perfil '%s' — se usa el predeterminado.\n"
                         "       disponibles:",
                         profile_arg.c_str());
            for (uint32_t i = 0; i < sess->profile_count(); ++i)
                std::fprintf(stderr, " %s", sess->profile_id(i).c_str());
            std::fprintf(stderr, "\n");
        }
    }
    std::fprintf(stdout, "[main] Session ready. game_id='%s'  has_pack=%d  profile='%s'\n",
                 sess->game_id(), static_cast<int>(sess->has_pack()),
                 sess->active_profile().c_str());

    // Audios (C-A4 paso 3): sustitución de audio EN VIVO desde el pack. Carga las
    // asignaciones firma→asset(+canales) del audio_events.toml del .ay y enciende
    // la sustitución por evento en tiempo real (mute selectivo de canales + HD en
    // sync). Sólo si el pack trae eventos — si no, el detector live no corre.
    sess->load_audio_events_from_pack();
    if (sess->audio_event_assignment_count() > 0) {
        sess->set_audio_runtime_substitution(true);
        std::fprintf(stdout, "[main] audio: %u evento(s) HD del pack → sustitución en vivo ON\n",
                     sess->audio_event_assignment_count());
    }

    // #345: `--hd-compose` encendía el compose por SUPRESIÓN (render B con el
    // original suprimido). Esa maquinaria murió con R-5 —el z-order lo da el
    // pase pri-1 de la escena— y se borró con la issue. El flag se sigue
    // ACEPTANDO para no romper un script que lo pase, pero avisa que ya no
    // hace nada en vez de fingir que hizo algo.
    if (hd_compose)
        std::fprintf(stdout, "[main] --hd-compose: retirado (#345) — el z-order "
                             "del HD lo da el pase pri-1 de la escena, sin "
                             "render extra\n");

    // Coarse lifecycle IPC (M2): emit a machine-readable status line on stdout at
    // key transitions so the spawning Ayther Play launcher can track this session.
    // El emisor central construye cada registro JSON completo; el resto de
    // stdout son logs humanos que el launcher reenvia sin interpretar.
    // #596: el `ready` lleva el manifest de la sesion. Es el hilo entre el
    // proceso vivo y su `launch.toml`: sin el, Play tiene un archivo en el disco
    // y un proceso corriendo sin manera de saber que son la misma partida — que
    // es justo lo que hace falta para detectar sesiones huerfanas (#601).
    // Spec 008 (TP-008.9): el `ready` dice también qué emulador corre la sesión.
    // Con `id` vacío (sin generación) el emisor omite los campos.
    const auto &generation = sess->emulation_generation();
    ayther::runtime::ReadyStatus ready{sess->game_id(),    sess->has_pack(),
                                       manifest_path,      generation.id,
                                       generation.version, generation.determinism_contract};
    emit_status(ready);
    // #600: «que se esta jugando», para el overlay de Play. Va aparte del
    // `ready` porque responden preguntas distintas: `ready` dice que la sesion
    // arranco —el overlay se cierra— y este dice QUE arranco, que es lo que se
    // muestra. Juntarlos obligaria a Play a mirar el mismo evento dos veces con
    // dos intenciones.
    emit_status(ayther::runtime::NowPlayingStatus{sess->game_id(), sess->game_id()});

    // #600: un AVISO no corta la sesion. Un pack cargado con todos los
    // subsistemas apagados anda igual —se ve el original— y tratarlo como error
    // cerraria una partida que estaba por empezar bien. Es ademas el estado
    // NORMAL del modo Original (#598), asi que avisar es lo unico correcto:
    // decirlo, y seguir.
    if (sess->has_pack() && sess->subsystems_enabled_mask() == 0) {
        emit_status(ayther::runtime::WarningStatus{
            ayther::runtime::RuntimeErrorCode::pack_no_active_subsystems,
            "el pack esta cargado pero ningun subsistema esta activo: "
            "se ve el juego original"});
    }

    if (crash_test) {
        emit_status(ayther::runtime::CrashTestStatus{});
        std::abort(); // prove the launcher survives an abnormal child exit
    }

    // -----------------------------------------------------------------------
    // Pack hotreload watcher  (v0.9.5) — frontend policy: watch the .ay file
    // and ask the session to reload. Debounces 100 ms to ride out multi-write
    // "atomic" saves (write temp → rename into place).
    // -----------------------------------------------------------------------
    std::optional<ayther::engine::PackWatcher> pack_watcher;
    if (!pack_path.empty()) {
        auto watcher = ayther::engine::PackWatcher::create(pack_path);
        if (watcher) {
            pack_watcher.emplace(std::move(*watcher));
        }
    }
    Uint64 reload_due_ms = 0; // non-zero while debounce is ticking
    if (pack_watcher)
        std::fprintf(stdout, "[main] Pack watcher active: %s\n", pack_path.c_str());

    // -----------------------------------------------------------------------
    // AytherRenderer — the motor's HD visual layer (R3.1). Owns the emu texture,
    // the HD tile cache, and the offscreen target; main.cpp blits its result to
    // the swapchain. Canvas = swapchain extent (1:1 final blit).
    // (CRT post-process is bypassed in R3.1; it returns inside the renderer in R3.2.)
    // -----------------------------------------------------------------------
    // The offscreen canvas is a 4:3 box that fits the window (not the raw window
    // size) so the Genesis 4:3 frame renders without horizontal stretch; the
    // present/CRT pillarbox it into the window with black bars.
    ayther::AytherRenderer renderer;
    bool renderer_ok = false;
    if (swap_ok) {
        const FitRect canvas_fit =
            aspect_fit(4, 3, swapchain.extent().width, swapchain.extent().height);
        renderer_ok = renderer.init(vulkan.engine_view(), static_cast<std::uint32_t>(canvas_fit.w),
                                    static_cast<std::uint32_t>(canvas_fit.h),
                                    shader_directory_string.c_str());
        if (!renderer_ok)
            std::fprintf(stderr, "[main] AytherRenderer::init failed — no HD render.\n");
        // #140: activar el tier del pack para la ALTURA del canvas ANTES de la
        // primera carga de texturas (los caches indexan por nombre — cambiar el
        // tier después no las recargaría). Packs legacy: no-op.
        if (const auto pack = sess->pack()) {
            pack.select_render_tier_for_height(static_cast<std::uint32_t>(canvas_fit.h));
            if (const auto tiers = pack.render_tiers(); !tiers.is_legacy())
                std::fprintf(stdout, "[main] Pack tiers 0x%x — canvas %dpx\n", tiers.bits(),
                             static_cast<int>(canvas_fit.h));
        }
    }
    // -----------------------------------------------------------------------
    // #561: pack overlays — this runtime is the Play frontend.
    //
    // The session reads and exposes them through pack_overlays(); the frontend
    // that renders them owns assembly of the layer stack (#390).
    //
    // `active_layer_stack` remains null when a pack has no overlays so the
    // renderer follows its default no-overlay path.
    // -----------------------------------------------------------------------
    AytherLayerStack pack_layer_stack;
    const AytherLayerStack *active_layer_stack = nullptr;
    const auto rebuild_pack_layer_stack = [&]() {
        pack_layer_stack = AytherLayerStack{};
        active_layer_stack = nullptr;
        if (!sess->has_pack()) {
            return;
        }
        const std::size_t appended_overlay_count =
            ayther_runtime::build_pack_overlay_stack(sess->pack_overlays(), pack_layer_stack);
        if (appended_overlay_count != 0U) {
            active_layer_stack = &pack_layer_stack;
            std::fprintf(stdout, "[main] Pack overlays: %zu layers\n", appended_overlay_count);
        }
    };
    rebuild_pack_layer_stack();

    // (The HD sprite overlay now lives inside the renderer — it renders into the
    //  offscreen target alongside the emu frame + tiles.)

    // -----------------------------------------------------------------------
    // VkPostProcess — CRT presentation pass (frontend, R3.2). Samples the
    // renderer's offscreen HD frame and renders it to the swapchain with CRT
    // scanlines + vignette. Optional: if the SPIR-V is missing, the present path
    // falls back to a plain blit. Re-bound to the offscreen view on init + resize
    // (kept in the frontend so the Lab can show the clean frame in R3.3).
    // -----------------------------------------------------------------------
    bool postprocess_ok = false;
    if (swap_ok && renderer_ok) {
        const std::string vertex_shader = (shader_directory / "postprocess.vert.spv").string();
        const std::string fragment_shader = (shader_directory / "postprocess.frag.spv").string();
        postprocess_ok =
            postprocess.init(vulkan, swapchain, vertex_shader.c_str(), fragment_shader.c_str());
        if (postprocess_ok)
            postprocess.set_source(vulkan, renderer.render_image());
        else {
            std::fprintf(stdout, "[main] VkPostProcess disabled — plain blit fallback.\n");
            emit_status(ayther::runtime::WarningStatus{
                ayther::runtime::RuntimeErrorCode::postprocess_degraded,
                "postprocesado no disponible; se conserva la presentacion original"});
        }
    }

    // -----------------------------------------------------------------------
    // Main loop
    // -----------------------------------------------------------------------
    Uint64 last_print_ms = SDL_GetTicks(); // frame index now comes from fv.frame_index

    // ---------------------------------------------------------------------------
    // Frame pacing — nanosecond precision via SDL_GetTicksNS / SDL_DelayNS.
    //
    // Frame duration is derived from retro_system_av_info.timing.fps so the
    // engine runs at the core's exact hardware rate:
    //   NTSC Mega Drive  → 59.9227 Hz  → 16,688,754 ns/frame
    //   PAL  Mega Drive  → 50.0000 Hz  → 20,000,000 ns/frame
    //
    // The old kFrameMs=16 ceiling (~62.5 Hz) ran faster than NTSC and caused
    // visible audio/video drift over time.  Clamped [20, 120] Hz to guard
    // against corrupt core metadata.
    // ---------------------------------------------------------------------------
    //
    // Tessera only knows its rate after the first frame (the Engine derives
    // it from the frame's tick span), so timing_fps() is 0 at this point and
    // the clamp would pin the session at 20 Hz. The pacing follows
    // timing_fps() whenever it reports a different rate.
    double pacing_fps = sess->timing_fps(); // from retro_system_av_info
    Uint64 frame_ns = 0;
    const auto set_frame_pacing = [&frame_ns](double fps) {
        const double fps_clamped = (fps < 20.0) ? 20.0 : (fps > 120.0) ? 120.0 : fps;
        frame_ns = static_cast<Uint64>(1'000'000'000.0 / fps_clamped);
        std::fprintf(stdout, "[main] Frame pacing: %.4f Hz  →  %" PRIu64 " ns/frame\n", fps_clamped,
                     frame_ns);
    };
    set_frame_pacing(pacing_fps);
    Uint64 next_frame_ns = SDL_GetTicksNS() + frame_ns;

    // --input-script: a pad timeline drives port 0 instead of the keyboard and
    // the gamepad, from power-on, and the run ends with its last frame. The
    // same masks reach libretro and Tessera, so both can be timed over the
    // same game. Seconds become frames at the console rate: Tessera reports
    // its rate only after the first frame.
    std::vector<std::uint16_t> script_buttons;
    std::size_t script_frame = 0;
    if (!options.input_script_path.empty()) {
        std::ifstream file(options.input_script_path, std::ios::binary);
        std::string text{std::istreambuf_iterator<char>{file}, std::istreambuf_iterator<char>{}};
        if (!file && !file.eof()) {
            std::fprintf(stderr, "[script] no se pudo leer %s\n",
                         options.input_script_path.c_str());
            return 64;
        }
        const auto parsed = ayther::minos::parse_pad_timeline(text);
        if (parsed.error != ayther::minos::TimelineParseError::none ||
            parsed.timeline.start.kind != ayther::minos::TimelineStartKind::power_on) {
            std::fprintf(
                stderr, "[script] guion inválido (%s, línea %zu)\n",
                parsed.error == ayther::minos::TimelineParseError::none
                    ? "start_state_unsupported"
                    : std::string(ayther::minos::timeline_parse_error_code(parsed.error)).c_str(),
                parsed.line);
            return 64;
        }
        const double script_fps = pacing_fps > 0.0 ? pacing_fps : 59.922743;
        auto compiled = ayther::minos::compile_pad_timeline(parsed.timeline, script_fps);
        if (compiled.error != ayther::minos::TimelineCompileError::none) {
            std::fprintf(
                stderr, "[script] guion inválido (%s, línea %zu)\n",
                std::string(ayther::minos::timeline_compile_error_code(compiled.error)).c_str(),
                compiled.line);
            return 64;
        }
        script_buttons = std::move(compiled.compiled.buttons);
        std::fprintf(stdout, "[script] %s: %zu pasos, %zu frames a %.4f Hz\n",
                     options.input_script_path.c_str(), parsed.timeline.steps.size(),
                     script_buttons.size(), script_fps);
    }
    const bool script_on = !script_buttons.empty();

    // --frame-log: one row per displayed frame. step = emulation and
    // substitution (AytherSession::step), work = the whole iteration before
    // the pacing wait, interval = from the previous iteration's start.
    std::ofstream frame_log;
    if (!options.frame_log_path.empty()) {
        frame_log.open(options.frame_log_path, std::ios::binary | std::ios::trunc);
        if (!frame_log) {
            std::fprintf(stderr, "[frame-log] no se pudo abrir %s\n",
                         options.frame_log_path.c_str());
            return 64;
        }
        frame_log
            << "frame,t_ms,step_ms,work_ms,interval_ms,pacing_hz,tile_ms,sprite_ms,audio_ms\n";
    }
    const Uint64 frame_log_t0 = SDL_GetTicksNS();
    Uint64 iteration_start_ns = 0, previous_iteration_ns = 0, step_ns = 0;

    // Input source (M3): SDL keyboard + gamepad → libretro RetroPad bitfield,
    // fed into the motor each frame via AytherSession::set_input.
    ayther::GameInput input{std::move(input_map)};
    // The pad of the next frame: the script's while it lasts, else the
    // keyboard and the gamepad.
    const auto next_input = [&]() -> std::uint16_t {
        const std::uint16_t polled = input.poll().bits();
        if (!script_on)
            return polled;
        return script_frame < script_buttons.size() ? script_buttons[script_frame++] : 0;
    };

    // In-game pause overlay + HD↔Original toggle (M4).
    if (swap_ok) {
        overlay.set_dialog_options(options.pause_dialog);
        if (!overlay.init(vulkan, swapchain, window))
            std::fprintf(stderr, "[main] PlayerOverlay::init failed — overlay disabled.\n");
    }
    bool hd_on_ = true;      // HD substitutions on by default; toggled by overlay or F1
    bool shaders_on_ = true; // #299: post-proceso de presentación (CRT)
    // #296: el perfil de SALIDA activo. Puntero a la tabla estatica del
    // Runtime: cambiar de perfil es mover este puntero, y por eso no hay que
    // reiniciar nada.
    const ayther::runtime::OutputProfile *out_profile_ = &ayther::runtime::output_profile_default();
    // #298: comparación con pantalla dividida. Apagada por default — cuesta un
    // segundo render por frame y no es el modo de jugar.
    bool capture_req_ = false;  // #300: F12 pidio una captura
    bool diagnose_req_ = false; // #302: F9 pidio el diagnostico
    // #302: el ultimo frame REAL medido. No un benchmark aparte: una
    // prueba sintetica mediria otra cosa que la que el jugador esta viendo.
    float last_frame_ms_ = 0.0f;
    bool split_on_ = false;
    bool split_vertical_ = false; // false = divisor vertical (izq/der)
    float split_pos_ = 0.5f;

    // #299: la configuración del jugador para ESTA combinación de juego y pack.
    //
    // Se carga antes del primer frame y se aplica sobre la sesión: si no se
    // aplicara acá, el panel mostraría lo guardado y el juego se vería con otra
    // cosa hasta que alguien abriera el menú.
    const std::filesystem::path &cfg_dir = runtime_config.paths().configuration_directory();
    std::string cfg_pack_name;
    if (const auto pack = sess->pack()) {
        cfg_pack_name = pack.info().name;
    }
    const std::filesystem::path cfg_file =
        ayther::player_config_path(cfg_dir, sess->game_id(), cfg_pack_name);
    static_assert(ayther::player_config_audio_bus_count == ayther::kAudioBusCount);
    auto player_cfg_result = ayther::player_config_load_checked(cfg_file);
    if (player_cfg_result.status == ayther::PlayerConfigLoadStatus::invalid ||
        player_cfg_result.status == ayther::PlayerConfigLoadStatus::unsupported_version ||
        player_cfg_result.status == ayther::PlayerConfigLoadStatus::io_error) {
        emit_status(ayther::runtime::WarningStatus{
            ayther::runtime::RuntimeErrorCode::config_invalid, player_cfg_result.diagnostic});
    }
    ayther::PlayerConfig player_cfg = std::move(player_cfg_result.config);
    {
        // Orden: primero el PERFIL y después la máscara guardada. El perfil
        // pisa la máscara, así que aplicarlo después borraría los ajustes
        // sueltos que el jugador dejó — y ésos son más específicos.
        if (!player_cfg.profile.empty())
            sess->set_profile(player_cfg.profile);
        if (player_cfg.have_subsystems) {
            // Se INTERSECTA con lo que este pack trae: la configuración puede
            // venir de una versión anterior del pack que traía más cosas, y
            // encender un subsistema ausente no lo hace aparecer — sólo dejaría
            // el panel mostrando algo que no pasa.
            uint32_t avail = 0;
            for (uint32_t i = 0; i < ayther::kSubsystemCount; ++i)
                if (sess->subsystem_availability(static_cast<ayther::Subsystem>(i)) !=
                    ayther::SubsystemAvailability::Absent)
                    avail |= (1u << i);
            sess->set_subsystems_enabled_mask(player_cfg.subsystems & avail);
        }
        for (uint32_t i = 0; i < ayther::kAudioBusCount; ++i) {
            sess->set_bus_volume(static_cast<ayther::AudioBus>(i), player_cfg.bus_gain[i]);
            sess->set_bus_muted(static_cast<ayther::AudioBus>(i), player_cfg.bus_muted[i]);
        }
        shaders_on_ = player_cfg.shaders_on;
        hd_on_ = player_cfg.hd_on;
        // #311: lo que Play pidio pisa lo guardado. Es mas especifico —el
        // jugador acaba de elegirlo— y ademas es la unica forma de que la
        // pantalla previa signifique algo cuando ya hay config guardada.
        if (subsystems_arg.has_value())
            sess->set_subsystems_enabled_mask(*subsystems_arg);
        if (mute_buses_arg.has_value())
            for (uint32_t i = 0; i < ayther::kAudioBusCount; ++i)
                sess->set_bus_muted(static_cast<ayther::AudioBus>(i),
                                    (*mute_buses_arg & (uint32_t{1} << i)) != 0);
        if (shaders_arg.has_value())
            shaders_on_ = *shaders_arg;
        // #296: el perfil de SALIDA. La precedencia la decide
        // `output_profile_resolve` y no este bloque: lo que el usuario
        // eligio gana sobre lo que el pack recomienda, y si no ganara,
        // «recomendar» seria imponer con otro nombre.
        std::string pack_output;
        if (const auto pack = sess->pack()) {
            pack_output = pack.info().recommended_output_profile;
        }
        const std::string user_output = !output_arg.empty() ? output_arg : player_cfg.output;
        out_profile_ = &ayther::runtime::output_profile_resolve(user_output, pack_output);
        player_cfg.output = std::string(out_profile_->id);
    }

    // Spec 002 (R6, BR-091): las texturas del catálogo del pack se decodifican
    // ANTES del primer frame con HD. Sin esto cada textura se decodifica de
    // forma síncrona en su primer uso (BR-092) y el hilo principal se para al
    // entrar a cada escena —Golden Axe: 384 ms al aparecer el título, 696 ms al
    // salir de la selección—; el reproductor de audio antepone silencio y la
    // música se oye a trompicones. La réplica de QA ya precalentaba; la sesión
    // de juego no. Se repite tras recargar el pack (las texturas se evictan).
    bool textures_prewarmed = false;
    const auto prewarm_pack_textures = [&](const char *why) {
        textures_prewarmed = true;
        if (!renderer_ok || !vulkan.is_ready())
            return;
        const auto pack = sess->pack();
        if (!pack)
            return;
        // Cola ociosa: el precalentado envía su propio command buffer y espera.
        if (const auto failure = vulkan.wait_idle("vkDeviceWaitIdle [texture prewarm]")) {
            ayther::runtime::vulkan::log_vk_failure(*failure);
            return;
        }
        const auto report =
            renderer.prewarm_textures(vulkan.engine_view(), pack, sess->catalog_texture_assets());
        std::fprintf(stdout,
                     "[main] HD textures prewarmed (%s): %u/%u resident, %u over budget, "
                     "%u missing, %.1f MB, decode %.0f ms, upload %.0f ms\n",
                     why, report.resident, report.assets, report.over_budget, report.failed,
                     static_cast<double>(report.gpu_bytes) / (1024.0 * 1024.0), report.decode_ms,
                     report.upload_ms);
    };

    // Last valid FrameView — kept alive across paused frames (step() not called
    // while paused, so the previous frame's pointers remain valid).
    static const ayther::FrameView kEmptyFrame{};
    const ayther::FrameView *last_fv = nullptr;
    std::uint64_t video_decoded_frames = 0;
    std::uint64_t last_video_sequence = 0;

    // #604 - reanudar, si Play dijo desde donde.
    //
    // Va DESPUES de aplicar la configuracion y ANTES del primer frame: cargado
    // antes, la config lo pisaria; cargado despues, el jugador veria un frame
    // de la pantalla de titulo antes del salto, que es exactamente el «arranco
    // de cero» que venia a evitar.
    //
    // Si falla, se juega igual desde el principio Y SE AVISA. Callarlo dejaria
    // a alguien creyendo que perdio la partida cuando el archivo sigue ahi; y
    // negarse a arrancar convertiria un guardado ilegible en un juego que no se
    // puede jugar.
    if (loaded_state) {
        const bool state_restored =
            loaded_state->loaded() && sess && sess->unserialize(loaded_state->bytes);
        if (state_restored) {
            std::fprintf(stdout, "[main] reanudado desde %s (%zu bytes)\n", load_state_arg.c_str(),
                         loaded_state->bytes.size());
        } else {
            emit_status(ayther::runtime::WarningStatus{
                ayther::runtime::RuntimeErrorCode::state_restore_failed,
                "no se pudo reanudar desde el guardado: se empieza de "
                "cero y el guardado sigue donde estaba"});
        }
    }

    const auto rebuild_presentation = [&](const int width, const int height) {
        if (width <= 0 || height <= 0 ||
            !swapchain.rebuild(vulkan, static_cast<std::uint32_t>(width),
                               static_cast<std::uint32_t>(height))) {
            swap_ok = false;
            return false;
        }
        swap_ok = true;
        if (renderer_ok) {
            const FitRect canvas =
                aspect_fit(4, 3, swapchain.extent().width, swapchain.extent().height);
            renderer.resize(vulkan.engine_view(), static_cast<std::uint32_t>(canvas.w),
                            static_cast<std::uint32_t>(canvas.h));
            if (postprocess_ok) {
                postprocess_ok = postprocess.rebuild(vulkan, swapchain);
                if (postprocess_ok) {
                    postprocess.set_source(vulkan, renderer.render_image());
                } else {
                    emit_status(ayther::runtime::WarningStatus{
                        ayther::runtime::RuntimeErrorCode::postprocess_degraded,
                        "fallo el rebuild del postprocesado; se usa blit simple"});
                }
            }
        }
        if (overlay.is_ready() && !overlay.rebuild(vulkan, swapchain)) {
            emit_status(ayther::runtime::WarningStatus{
                ayther::runtime::RuntimeErrorCode::vulkan_frame_failed,
                "no se pudo reconstruir el overlay"});
        }
        return true;
    };

    bool running = true;
    bool was_paused = false;
    while (running) {
        previous_iteration_ns = iteration_start_ns;
        iteration_start_ns = SDL_GetTicksNS();
        step_ns = 0;
        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            // M4: overlay consumes the event first (ImGui keyboard/gamepad nav).
            overlay.handle_event(event);
            input.handle_event(event); // gamepad hotplug

            if (event.type == SDL_EVENT_QUIT) {
                running = false;
            } else if (event.type == SDL_EVENT_KEY_DOWN) {
                // Escape — toggle pause (both while playing and to resume).
                if (event.key.scancode == SDL_SCANCODE_ESCAPE)
                    overlay.toggle_pause();
                // F1 — toggle HD mode instantly (without opening the menu).
                if (event.key.scancode == SDL_SCANCODE_F1) {
                    hd_on_ = !hd_on_;
                    std::fprintf(stdout, "[main] HD mode: %s\n", hd_on_ ? "ON" : "OFF");
                }
                // #298: F2 enciende y apaga la comparacion dividida; F3 cambia
                // la orientacion. Se ocultan SIN reiniciar --es un criterio de
                // la issue-- porque el modo es solo un `if` en el present.
                if (event.key.scancode == SDL_SCANCODE_F2) {
                    split_on_ = !split_on_;
                    std::fprintf(stdout, "[main] split: %s\n", split_on_ ? "ON" : "OFF");
                }
                if (event.key.scancode == SDL_SCANCODE_F12)
                    capture_req_ = true;
                if (event.key.scancode == SDL_SCANCODE_F9)
                    diagnose_req_ = true;
                // #296: F4 cicla el perfil de SALIDA. Sin reiniciar nada —
                // cambiar de perfil es mover un puntero a la tabla estatica.
                if (event.key.scancode == SDL_SCANCODE_F4) {
                    const auto all = ayther::runtime::output_profiles();
                    std::size_t cur = 0;
                    for (std::size_t i = 0; i < all.size(); ++i)
                        if (&all[i] == out_profile_)
                            cur = i;
                    out_profile_ = &all[(cur + 1) % all.size()];
                    // Ciclar es ELEGIR: a partir de aca manda el usuario y
                    // no la recomendacion del pack.
                    player_cfg.output = std::string(out_profile_->id);
                    ayther::player_config_save(cfg_file, player_cfg);
                    std::fprintf(stdout, "[main] salida: %.*s\n",
                                 static_cast<int>(out_profile_->name.size()),
                                 out_profile_->name.data());
                }
                if (event.key.scancode == SDL_SCANCODE_F3 && split_on_)
                    split_vertical_ = !split_vertical_;
                // Mover el divisor con el teclado en pasos, ademas del arrastre
                // con el mouse: en un split lo que se compara suele ser un
                // detalle, y arrastrar con precision de un pixel es peor que
                // empujarlo de a poco.
                if (split_on_ && event.key.scancode == SDL_SCANCODE_LEFT)
                    split_pos_ = split_pos_ > 0.02f ? split_pos_ - 0.02f : 0.0f;
                if (split_on_ && event.key.scancode == SDL_SCANCODE_RIGHT)
                    split_pos_ = split_pos_ < 0.98f ? split_pos_ + 0.02f : 1.0f;
            } else if (event.type == SDL_EVENT_MOUSE_MOTION && split_on_) {
                // Arrastre: solo con el boton apretado. Mover el divisor con el
                // mouse suelto haria imposible mirar una zona sin que se corra.
                if (event.motion.state & SDL_BUTTON_LMASK) {
                    int w = 1, h = 1;
                    SDL_GetWindowSize(window, &w, &h);
                    const float t = split_vertical_
                                        ? (h ? event.motion.y / static_cast<float>(h) : 0.5f)
                                        : (w ? event.motion.x / static_cast<float>(w) : 0.5f);
                    split_pos_ = t < 0.0f ? 0.0f : (t > 1.0f ? 1.0f : t);
                }
            } else if (event.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN) {
                // Guide / Home button → pause (system-level, not a game button).
                if (event.gbutton.button == SDL_GAMEPAD_BUTTON_GUIDE)
                    overlay.toggle_pause();
                // #298 con GAMEPAD: el criterio de la issue pide moverlo con
                // mouse O gamepad. Los hombros mueven el divisor y el stick
                // click lo enciende -- sin robarle botones al juego, que es lo
                // que pasaria usando la cruceta o los de accion.
                if (event.gbutton.button == SDL_GAMEPAD_BUTTON_RIGHT_STICK)
                    split_on_ = !split_on_;
                if (split_on_ && event.gbutton.button == SDL_GAMEPAD_BUTTON_LEFT_SHOULDER)
                    split_pos_ = split_pos_ > 0.05f ? split_pos_ - 0.05f : 0.0f;
                if (split_on_ && event.gbutton.button == SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER)
                    split_pos_ = split_pos_ < 0.95f ? split_pos_ + 0.05f : 1.0f;
            } else if (event.type == SDL_EVENT_WINDOW_RESIZED && swap_ok) {
                // Only rebuild when it is the *main* game window that resized.
                const SDL_WindowID game_wid = SDL_GetWindowID(window);
                if (event.window.windowID == game_wid) {
                    (void)rebuild_presentation(event.window.data1, event.window.data2);
                }
            }
        }

        // ---- Pack hotreload (v0.9.5) ----------------------------------------
        // poll() drains the OS event queue; set a 100 ms debounce timer on
        // the first change so multi-write saves don't trigger double reloads.
        if (pack_watcher && pack_watcher->poll()) {
            if (reload_due_ms == 0)
                reload_due_ms = SDL_GetTicks() + 100;
        }
        if (reload_due_ms != 0 && SDL_GetTicks() >= reload_due_ms) {
            reload_due_ms = 0;
            std::fprintf(stdout, "[main] Pack change detected — hotreloading %s\n",
                         pack_path.c_str());

            // GPU must be idle before freeing textures that may be in flight.
            if (vulkan.is_ready()) {
                if (const auto failure = vulkan.wait_idle("vkDeviceWaitIdle [pack hot reload]")) {
                    ayther::runtime::vulkan::log_vk_failure(*failure);
                    running = false;
                    continue;
                }
            }

            // Evict GPU texture caches so next frame re-fetches from new pack
            // (the renderer evicts both its tile cache and the sprite textures).
            renderer.evict_pack_textures(vulkan.engine_view());

            // The session re-opens the pack from disk and rewires the script +
            // substitutors (and reloads scripts/init.lua). The frontend only had
            // to evict its GPU caches above.
            const auto rr = sess.reload_pack(pack_path);
            if (!pack_path_arg.empty() && (!rr || !sess->has_pack())) {
                emit_status(ayther::runtime::WarningStatus{
                    ayther::runtime::RuntimeErrorCode::pack_open_failed,
                    rr ? "el pack solicitado desaparecio durante la recarga" : rr.error.message});
                return ayther::runtime::exit_code(
                    ayther::runtime::RuntimeExitCode::pack_open_failed);
            }
            if (rr) {
                if (sess->has_pack()) {
                    // #140: el reload re-abre el pack (tier default = el más
                    // alto) → re-activar el tier del canvas vigente.
                    if (const auto pack = sess->pack(); pack && renderer_ok) {
                        pack.select_render_tier_for_height(renderer.render_image().extent.height);
                    }
                    // Las texturas se evictaron arriba: el próximo frame con HD
                    // las precalienta de nuevo en vez de decodificarlas una a una.
                    textures_prewarmed = false;
                    std::fprintf(stdout, "[main] Pack reloaded  game=%s\n", sess->game_id());
                } else {
                    std::fprintf(stdout, "[main] Pack gone — continuing without assets\n");
                }
                // #561: el stack de Acetatos es del pack — se rearma con él
                // (y se apaga si el pack se fue). Las texturas ya se
                // evictaron arriba, así que las láminas nuevas se re-fetchean.
                rebuild_pack_layer_stack();
            } else {
                std::fprintf(stderr, "[main] Pack reload failed: %s\n", rr.error.message.c_str());
            }
        }
        // ---------------------------------------------------------------------

        // Advance the emulation. While paused, step() is frozen so the last
        // FrameView remains valid (its pointers live until the next step()).
        //   Backspace → rewind   (R6, walk back through the savestate ring)
        //   Tab held  → fast-forward (R6, run extra frames per displayed frame)
        // M4: skip stepping while the pause overlay is open.
        // Leaving the menu: the button that closed it (A on «Continuar», Guide,
        // Escape) is still held and must not reach the game as a new press —
        // on a character-select screen it picked the character.
        if (was_paused && !overlay.is_paused())
            input.arm_resume_gate();
        was_paused = overlay.is_paused();
        if (!overlay.is_paused()) {
            const bool *keys = SDL_GetKeyboardState(nullptr);
            const bool rewinding = keys && keys[SDL_SCANCODE_BACKSPACE];
            const bool ffwd = keys && keys[SDL_SCANCODE_TAB];

            // El modo HD también gatea el matcher de sets de plano (Utilería y
            // Glifos del pack): suprime los tiles originales, así que en modo
            // Original tiene que estar apagado o quedan agujeros. Se hace acá,
            // ANTES del step, porque la supresión ocurre en produce_frame —
            // pasarlo sólo a renderer.render() no alcanza.
            sess->set_hd_enabled(hd_on_);
            // Y las texturas que ese modo va a pedir, residentes antes de que
            // el frame las necesite (arranque, F1 o el menú, recarga del pack).
            if (hd_on_ && !textures_prewarmed)
                prewarm_pack_textures(last_fv ? "HD on" : "session start");
            // …y el AUDIO con él (#297). La sustitución en vivo se encendía una
            // sola vez al cargar el pack y no se apagaba nunca, así que poner
            // «HD Mode: OFF» dejaba la imagen original con la música HD encima
            // — el toggle decía una cosa y sonaba otra. El alcance de la issue
            // pide justamente que video y audio cambien SINCRONIZADOS.
            // Sólo si el pack trae eventos: sin asignaciones no hay nada que
            // sustituir y encenderlo sería levantar el detector al pedo.
            // «Modo HD: desactivado» es un BYPASS de assets, no el apagado
            // explícito: la sustitución sigue encendida (set_pack la activó),
            // los streams HD callan, suena el original y el bookkeeping de
            // instancias sigue el reloj emulado. Al volver a activarlo la
            // música HD reanuda con su offset, sin esperar otro key-on. Con
            // set_audio_runtime_substitution(false) se descartaban las
            // instancias y al reactivar seguía sonando el original hasta el
            // próximo anclaje de la Secuencia.
            if (sess->audio_event_assignment_count() > 0)
                sess->set_audio_live_bypass(!hd_on_);

            if (rewinding) {
                if (const ayther::FrameView *rv = sess->rewind_step())
                    last_fv = rv; // walked back one frame
                // else: buffer exhausted — hold on the oldest frame
            } else {
                const Uint64 step_start_ns = SDL_GetTicksNS();
                sess->set_input(0, next_input());
                last_fv = &sess->step();
                if (ffwd) {
                    // Run a few extra frames this display tick (capped) — each
                    // still feeds the rewind ring + audio. ~4× speed.
                    for (int i = 0; i < 3; ++i) {
                        sess->set_input(0, next_input());
                        last_fv = &sess->step();
                    }
                }
                step_ns = SDL_GetTicksNS() - step_start_ns;
            }
        }
        const ayther::FrameView &fv = last_fv ? *last_fv : kEmptyFrame;

        // --frames N (dev/CI): clean exit once N frames have been emulated, so the
        // launcher slice + headless tests get a deterministic, self-terminating run.
        // #502: captura programada (mismo camino que F12) — el e2e del pack sin
        // teclado: SDL no recibe teclas sintéticas.
        for (const std::uint64_t capture_frame : capture_at)
            if (fv.frame_index == capture_frame)
                capture_req_ = true;
        if (frames_limit > 0 && fv.frame_index >= frames_limit) {
            std::fprintf(stdout, "[main] --frames %" PRIu64 " reached; exiting cleanly.\n",
                         frames_limit);
            running = false; // the authoritative exit status is emitted post-loop
        }
        if (script_on && script_frame >= script_buttons.size() && running) {
            std::fprintf(stdout, "[script] fin del guion (%zu frames); saliendo.\n",
                         script_buttons.size());
            running = false;
        }
        if (fv.video_y != nullptr && fv.video_seq != last_video_sequence) {
            ++video_decoded_frames;
            last_video_sequence = fv.video_seq;
        }

        // ----------------------------------------------------------------
        // Sonic RAM reads (debug overlay)
        // ----------------------------------------------------------------
        const auto telemetry = ayther::runtime::decode_sonic_telemetry(
            std::span<const std::uint8_t>{sess->work_ram(), sess->work_ram_size()});
        const auto px = telemetry.x;
        const auto py = telemetry.y;
        const auto vx = telemetry.velocity_x;
        const auto vy = telemetry.velocity_y;
        const bool xy_ok = telemetry.has_position;
        const bool vel_ok = telemetry.has_velocity;

        // ---- Vulkan present path ------------------------------------------
        if (swap_ok && renderer_ok && fv.fb_pixels) {
            if (auto acquired_frame = swapchain.begin_frame(vulkan); acquired_frame.has_value()) {
                AcquiredFrame &frame = *acquired_frame;
                const auto pack = sess->pack(); // typed borrowed HD assets
                const VkCommandBuffer cmd = frame.command_buffer();

                // The motor renders the emulator frame + HD tile/sprite subs
                // into its offscreen image.  hd_on_ = false → emu frame only
                // (Original mode, M4).
                // #298: comparación con pantalla dividida.
                //
                // El MISMO FrameView se renderiza dos veces —original y HD— en
                // el mismo comando, y la copia intermedia vive en la imagen de
                // comparación del renderer (#305). Por eso las dos mitades no
                // se pueden desincronizar: no existe el estado intermedio donde
                // una avance sin la otra.
                //
                // Cuesta un segundo render por frame, y por eso sólo se paga
                // cuando el modo está encendido.
                bool split_ready = false;
                if (split_on_ && hd_on_) {
                    renderer.render(vulkan.engine_view(), cmd, fv, pack,
                                    /*hd=*/false, active_layer_stack);
                    split_ready = renderer.capture_compare(vulkan.engine_view(), cmd);
                }
                renderer.render(vulkan.engine_view(), cmd, fv, pack, hd_on_, active_layer_stack);

                // Present the offscreen HD frame: CRT post-process (samples it)
                // when the shaders are present, else a plain blit. Both leave the
                // swapchain in TRANSFER_DST for finalize().
                if (split_ready) {
                    // El post-proceso queda fuera del split a propósito: mezcla
                    // las dos mitades en un solo pase y compararlas con el CRT
                    // encima compararía el shader, no la remasterización.
                    VkPresent::blit_split_to_swapchain(
                        vulkan, frame, renderer.compare_render_image(), renderer.render_image(),
                        split_pos_, split_vertical_);
                } else if (postprocess_ok) {
                    const AytherShaderParams &sp = fv.shader_params;
                    const float time_s = static_cast<float>(SDL_GetTicks()) * 0.001f;
                    // #296: el perfil ESCALA lo que el pack pidio y pone lo
                    // suyo cuando el pack no pidio nada. Las dos mitades de esa
                    // regla viven en `output_shader`, que se prueba sin GPU.
                    const ayther::runtime::OutputShader fx =
                        shaders_on_ ? ayther::runtime::output_shader(*out_profile_, sp.crt_strength,
                                                                     sp.scan_strength, sp.vignette)
                                    : ayther::runtime::OutputShader{0.0f, 0.0f, 0.0f, 0.0f};

                    // Y el rect: el ESCALADO tambien es del perfil.
                    //
                    // La fuente que se le pasa NO es la misma en los dos modos,
                    // y no es un descuido:
                    //
                    //   · Fit sólo mira el ASPECTO, y el del canvas offscreen es
                    //     4:3 exacto. Pasarle el nativo (320x224 = 10:7) movería
                    //     la imagen dos píxeles y estiraría lo que hoy calza.
                    //   · Integer mira el TAMAÑO: el múltiplo entero es del alto
                    //     NATIVO —224 o 240 líneas—, que es lo que hace que cada
                    //     fila del juego ocupe las mismas filas de pantalla. Con
                    //     el canvas HD no entraría ni ×1 y «Pixel-perfect»
                    //     caería siempre a fit, que es no hacer nada.
                    const uint32_t emu_h_px = fv.fb_height ? fv.fb_height : kEmuH;
                    const bool use_integer_scaling =
                        out_profile_->scaling == ayther::runtime::OutputScaling::Integer;
                    const ayther::runtime::OutputRect r =
                        use_integer_scaling
                            ? ayther::runtime::output_rect(*out_profile_, (emu_h_px * 4 + 1) / 3,
                                                           emu_h_px, swapchain.extent().width,
                                                           swapchain.extent().height)
                            : ayther::runtime::output_rect(*out_profile_, 4, 3,
                                                           swapchain.extent().width,
                                                           swapchain.extent().height);
                    postprocess.apply(vulkan, frame, static_cast<float>(swapchain.extent().width),
                                      static_cast<float>(swapchain.extent().height),
                                      static_cast<float>(emu_h_px), time_s,
                                      OutDestRect{r.x, r.y, r.w, r.h}, out_profile_->smoothing,
                                      fx.crt, fx.scan, fx.vignette,
                                      // #230 EM-7.2: el sangrado NTSC es ABSOLUTO del perfil
                                      // y no un escalado de lo que pide el pack — el autor no
                                      // autora un `ntsc`, porque el sangrado no es una
                                      // decision sobre su arte sino sobre que televisor imita
                                      // quien mira. Escalarlo contra un valor que nadie
                                      // autora daria siempre cero.
                                      fx.ntsc);
                } else {
                    VkPresent::blit_to_swapchain(vulkan, frame, renderer.render_image(),
                                                 out_profile_->scaling ==
                                                     ayther::runtime::OutputScaling::Integer,
                                                 out_profile_->smoothing);
                }

                // #300: captura comparativa sincronizada.
                //
                // El «mismo frame lógico» no se consigue coordinando dos
                // capturas: se consigue no teniendo dos. `export_frame` NO
                // avanza la emulación —renderiza el `fv` que ya está— así que
                // las tres imágenes salen del mismo cuadro por construcción.
                //
                // Se hace fuera del camino de present y una sola vez: cuesta
                // dos renders y dos esperas de fence, y eso a 60 fps se nota.
                // #302: el diagnóstico. Mide lo que se puede medir sin
                // hardware de referencia y SUGIERE un perfil de salida — no lo
                // aplica: un asistente que cambia lo que midió convierte una
                // recomendación en una imposición.
                //
                // El informe se escribe en un archivo LOCAL. No hay red en este
                // camino, así que «no recopila información sin consentimiento»
                // es una propiedad del código y no una promesa.
                if (diagnose_req_) {
                    diagnose_req_ = false;
                    ayther::DiagnosticReport dr;
                    dr.vulkan = has_vulkan;
                    if (const SDL_DisplayMode *dm =
                            SDL_GetCurrentDisplayMode(SDL_GetPrimaryDisplay())) {
                        dr.display_w = static_cast<uint32_t>(dm->w);
                        dr.display_h = static_cast<uint32_t>(dm->h);
                        dr.refresh_hz = dm->refresh_rate;
                    }
                    // La escala entera se mide contra la VENTANA y no contra el
                    // escritorio: es donde el juego se va a ver, y en ventana
                    // los números son otros.
                    {
                        int ww = 0, wh = 0;
                        SDL_GetWindowSize(window, &ww, &wh);
                        if (ww > 0 && wh > 0) {
                            const uint32_t kx = static_cast<uint32_t>(ww) / kEmuW;
                            const uint32_t ky = static_cast<uint32_t>(wh) / kEmuH;
                            dr.integer_scale = kx < ky ? kx : ky;
                        }
                    }
                    // El frame medido es el ÚLTIMO real, no un benchmark
                    // aparte: correr una prueba sintética mediría otra cosa que
                    // la que el jugador está viendo.
                    dr.frame_ms = last_frame_ms_;
                    {
                        SDL_AudioSpec spec{};
                        int frames = 0;
                        if (SDL_GetAudioDeviceFormat(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec,
                                                     &frames)) {
                            dr.audio_freq = spec.freq;
                            dr.audio_channels = spec.channels;
                            if (spec.freq > 0)
                                dr.buffer_latency_ms =
                                    1000.0f * static_cast<float>(frames) / spec.freq;
                        }
                    }
                    if (has_vulkan) {
                        VkPhysicalDeviceProperties props{};
                        vkGetPhysicalDeviceProperties(vulkan.physical_device(), &props);
                        dr.gpu_name = props.deviceName;
                    }
                    ayther::diagnose_suggest(dr);

                    const std::filesystem::path dp = runtime_config.paths().diagnostics_file();
                    std::error_code dec;
                    std::filesystem::create_directories(dp.parent_path(), dec);
                    std::ofstream df(dp, std::ios::binary | std::ios::trunc);
                    const std::string md = ayther::diagnostic_report_markdown(dr);
                    if (df)
                        df.write(md.data(), static_cast<std::streamsize>(md.size()));
                    std::fprintf(stdout,
                                 "[main] diagnostico: sugiere '%s' — %s\n           informe: %s\n",
                                 dr.suggested.c_str(), dr.reason.c_str(), dp.string().c_str());
                }

                if (capture_req_) {
                    capture_req_ = false;
                    if (renderer.readback_init(vulkan.engine_view())) {
                        const VkExtent2D ex = renderer.render_image().extent;
                        std::vector<uint8_t> orig;
                        const auto capture_bytes = ayther::capture_pixel_bytes(ex.width, ex.height);
                        if (capture_bytes.has_value()) {
                            if (const uint8_t *p0 =
                                    renderer.export_frame(vulkan.engine_view(), fv, pack,
                                                          /*hd=*/false, active_layer_stack)) {
                                orig.assign(p0, p0 + *capture_bytes);
                            }
                        }
                        const uint8_t *p1 = renderer.export_frame(vulkan.engine_view(), fv, pack,
                                                                  /*hd=*/true, active_layer_stack);
                        if (!orig.empty() && p1) {
                            ayther::CaptureMeta m;
                            m.game_id = sess->game_id();
                            m.pack_name = cfg_pack_name;
                            if (const auto current_pack = sess->pack()) {
                                m.pack_build = current_pack.info().build_id;
                            }
                            m.profile = sess->active_profile();
                            char ts[32];
                            const std::time_t now = std::time(nullptr);
                            std::tm utc{};
#ifdef _WIN32
                            const bool has_utc = gmtime_s(&utc, &now) == 0;
#else
                            const bool has_utc = gmtime_r(&now, &utc) != nullptr;
#endif
                            if (!has_utc ||
                                std::strftime(ts, sizeof(ts), "%Y-%m-%dT%H:%M:%S", &utc) == 0) {
                                std::snprintf(ts, sizeof(ts), "unknown-time");
                            }
                            m.timestamp = ts;
                            m.width = ex.width;
                            m.height = ex.height;
                            std::string base = "captura-";
                            base += ts;
                            for (char &c : base)
                                if (c == ':')
                                    c = '-';
                            const auto capture_result = capture_service.write(
                                runtime_config.paths().captures_directory(), base, ex.width,
                                ex.height, orig, std::span<const std::uint8_t>{p1, *capture_bytes},
                                split_pos_, split_vertical_, m);
                            std::fprintf(stdout, "[main] captura: %s\n",
                                         capture_result ? capture_result.prefix.c_str() : "FALLO");
                            if (!capture_result) {
                                emit_status(ayther::runtime::WarningStatus{
                                    ayther::runtime::RuntimeErrorCode::capture_failed,
                                    "no se pudo publicar el conjunto completo de captura"});
                            }
                        } else if (!capture_bytes.has_value()) {
                            emit_status(ayther::runtime::WarningStatus{
                                ayther::runtime::RuntimeErrorCode::capture_failed,
                                "las dimensiones de captura exceden el rango admitido"});
                        }
                        renderer.readback_shutdown(vulkan.engine_view());
                    }
                }

                // M4: pause overlay — draws the menu over the swapchain image
                // (after CRT/blit, before finalize). No-op when not paused.
                overlay.render(vulkan, frame, hd_on_, running, sess.get(), &player_cfg,
                               &shaders_on_);
                // #299: guardar al SALIR del panel, no en cada movimiento de un
                // slider — eso escribiría el archivo sesenta veces por segundo.
                if (overlay.take_config_dirty() && !overlay.is_paused()) {
                    player_cfg.hd_on = hd_on_;
                    ayther::player_config_save(cfg_file, player_cfg);
                }

                // Transition swap → PRESENT_SRC_KHR.
                VkPresent::finalize(vulkan, frame);

                if (!swapchain.end_frame(vulkan, frame)) {
                    int w, h;
                    SDL_GetWindowSizeInPixels(window, &w, &h);
                    (void)rebuild_presentation(w, h);
                }
            } else {
                // Acquire can fail because the surface became out-of-date or
                // because recording could not start. Replace the whole frame
                // state before trying again; never reuse an acquired image.
                int w, h;
                SDL_GetWindowSizeInPixels(window, &w, &h);
                (void)rebuild_presentation(w, h);
            }
        }

        Uint64 now_ms = SDL_GetTicks();
        // #302: el costo del frame que se acaba de presentar. Promediado
        // suavemente para que el diagnostico no dependa de un pico suelto —
        // una carga de asset o un cambio de escena moverian el numero y la
        // sugerencia saldria distinta segun cuando se apreto la tecla.
        {
            static Uint64 prev_ms = 0;
            if (prev_ms) {
                const float dt = static_cast<float>(now_ms - prev_ms);
                last_frame_ms_ = last_frame_ms_ > 0.0f ? last_frame_ms_ * 0.9f + dt * 0.1f : dt;
            }
            prev_ms = now_ms;
        }
        if (now_ms - last_print_ms >= 1000) {
            std::fprintf(stdout,
                         "[frame %5" PRIu64 "]"
                         "  XY=(%5d,%5d)"
                         "  vel=(%4d,%4d)"
                         "  tiles=%u  sprites=%u  audio=%u"
                         "  vk=%s\n",
                         fv.frame_index, xy_ok ? px : -1, xy_ok ? py : -1, vel_ok ? vx : 0,
                         vel_ok ? vy : 0, fv.unique_tile_count, fv.unique_sprite_count,
                         fv.unique_audio_count, swap_ok ? vulkan.gpu_name().c_str() : "off");
            last_print_ms = now_ms;
        }

        // (audio SFX reaping now happens inside AytherSession::step())

        {
            if (const double fps = sess->timing_fps();
                fps > 0.0 && std::abs(fps - pacing_fps) > 0.001) {
                pacing_fps = fps;
                set_frame_pacing(fps);
            }
            const Uint64 now_ns = SDL_GetTicksNS();
            if (frame_log.is_open()) {
                char row[160];
                const int n = std::snprintf(
                    row, sizeof(row), "%" PRIu64 ",%.3f,%.3f,%.3f,%.3f,%.4f,%.3f,%.3f,%.3f\n",
                    static_cast<std::uint64_t>(fv.frame_index),
                    static_cast<double>(now_ns - frame_log_t0) / 1e6,
                    static_cast<double>(step_ns) / 1e6,
                    static_cast<double>(now_ns - iteration_start_ns) / 1e6,
                    previous_iteration_ns
                        ? static_cast<double>(iteration_start_ns - previous_iteration_ns) / 1e6
                        : 0.0,
                    1e9 / static_cast<double>(frame_ns), static_cast<double>(fv.tile_ms),
                    static_cast<double>(fv.sprite_ms), static_cast<double>(fv.audio_ms));
                if (n > 0)
                    frame_log.write(row, std::min<std::streamsize>(n, sizeof(row) - 1));
            }
            if (now_ns < next_frame_ns)
                SDL_DelayNS(next_frame_ns - now_ns);
            else
                next_frame_ns = now_ns; // fell behind — resync, don't chase missed frames
            next_frame_ns += frame_ns;
        }
    }

    // -----------------------------------------------------------------------
    // Shutdown
    // -----------------------------------------------------------------------

    std::fprintf(stdout,
                 "[main] Playback completed: has_pack=%d video_decoded_frames=%" PRIu64 "\n",
                 static_cast<int>(sess->has_pack()), video_decoded_frames);

    // ---- Cloud save: serialize state before teardown (M7) -------------------
    // Saves the full emulator savestate to the platform data directory so the
    // Rust launcher can upload it to the Hub for cloud sync.  Best-effort:
    // if serialization fails, the game still exits cleanly (no data loss,
    // just no cloud upload this session).
    std::string savestate_path;
    std::vector<std::uint8_t> state_data;
    if (sess && sess->serialize(state_data)) {
        const auto &session_generation = sess->emulation_generation();
        ayther::runtime::SaveStateGeneration state_generation;
        if (!session_generation.id.empty()) {
            state_generation = {session_generation.id, session_generation.determinism_contract};
        }
        const auto saved = save_state_store.save(runtime_config.saves_directory(), sess->game_id(),
                                                 sess->active_profile(), rom_crc32_arg, state_data,
                                                 {}, state_generation);
        if (saved) {
            savestate_path = saved.path.string();
            std::fprintf(stdout, "[main] guardado: %zu bytes -> %s\n", state_data.size(),
                         savestate_path.c_str());
        } else {
            std::fprintf(stderr, "[main] no se pudo escribir el guardado: %s\n",
                         saved.diagnostic.c_str());
            emit_status(ayther::runtime::WarningStatus{saved.error, saved.diagnostic});
        }
    }

    // Coarse lifecycle IPC (M2 / M7): emit exit event with optional savestate
    // path so the launcher can upload the cloud save.
    emit_status(ayther::runtime::ExitStatus{savestate_path.empty()
                                                ? std::optional<std::string>{}
                                                : std::optional<std::string>{savestate_path}});

    // Stop the file watcher before any Rust/Vulkan teardown.
    pack_watcher.reset();

    // Export the tile catalog, then drop the session. Its destructor frees the
    // emulator host, every hasher/substitutor, the Lua script and the pack, and
    // shuts down audio — all via RAII (replaces the hand-written teardown).
    std::fprintf(stdout, "[main] Dumping tiles → tile_catalog.toml\n");
    sess->dump_tile_catalog("tile_catalog.toml");
    sess.reset();

    // Destroy Vulkan objects in reverse creation order.
    // vkDeviceWaitIdle before any teardown.
    if (vulkan.is_ready()) {
        if (const auto failure = vulkan.wait_idle("vkDeviceWaitIdle [main teardown]")) {
            ayther::runtime::vulkan::log_vk_failure(*failure);
        }
        renderer.shutdown(vulkan.engine_view()); // Engine offscreen resources
    }
    return 0;
}
