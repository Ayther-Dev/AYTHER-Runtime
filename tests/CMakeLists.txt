# ---------------------------------------------------------------------------
# runtime/tests — los oráculos del game-session host (ADR-004 §3, E8).
#
# Cada test compila fuentes de `runtime/src` y por eso vive ACÁ y no en el
# `tests/` de la raíz, que es del motor: un oráculo va con lo que prueba. El día
# del corte este directorio viaja entero con `ayther-runtime`, sin arreglos.
#
# Lo que necesitan del motor lo toman del paquete —`Ayther::engine`, que ya
# encontró runtime/CMakeLists.txt— (E8.1); nada de acá incluye `engine/src`.
# ---------------------------------------------------------------------------
find_program(AYTHER_PWSH_EXECUTABLE NAMES pwsh)
add_executable(file_reservation_tests file_reservation_test.cpp)
target_include_directories(file_reservation_tests PRIVATE ../src)
add_test(NAME file_reservation COMMAND file_reservation_tests)
add_test(NAME file_reservation_cli COMMAND ${CMAKE_COMMAND}
    "-DRUNTIME_EXE=$<TARGET_FILE:ayther_runtime>"
    "-DTEST_DIR=${CMAKE_CURRENT_BINARY_DIR}/reservation-cli"
    -P ${CMAKE_CURRENT_SOURCE_DIR}/file_reservation_cli_test.cmake)
add_library(trust_session_core SHARED trust_session_core.cpp)
add_executable(capture_acceptance_screens EXCLUDE_FROM_ALL capture_acceptance_screens.cpp)
target_link_libraries(capture_acceptance_screens PRIVATE Ayther::engine)
set_target_properties(capture_acceptance_screens PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)
add_executable(trust_registry_tests trust_registry_test.cpp ../src/trust_registry.cpp)
target_include_directories(trust_registry_tests PRIVATE ../src)
target_link_libraries(trust_registry_tests PRIVATE Ayther::engine tomlplusplus::tomlplusplus)
set_target_properties(trust_registry_tests PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)
add_test(NAME trust_registry COMMAND trust_registry_tests
    ${CMAKE_CURRENT_SOURCE_DIR}/trust $<TARGET_FILE:trust_session_core> ${CMAKE_CURRENT_BINARY_DIR}/trust-session)
add_test(NAME trust_registry_cli COMMAND ${CMAKE_COMMAND}
    -DRUNTIME_EXE=$<TARGET_FILE:ayther_runtime> -DCORE=$<TARGET_FILE:trust_session_core>
    -DFIXTURES=${CMAKE_CURRENT_SOURCE_DIR}/trust -DTEST_DIR=${CMAKE_CURRENT_BINARY_DIR}/trust-cli
    -P ${CMAKE_CURRENT_SOURCE_DIR}/trust_registry_cli_test.cmake)
set_tests_properties(trust_registry_cli PROPERTIES ENVIRONMENT "SDL_VIDEO_DRIVER=dummy;SDL_AUDIO_DRIVER=dummy")
if(AYTHER_PWSH_EXECUTABLE)
    add_test(
        NAME native_engine_lock_contract
        COMMAND ${AYTHER_PWSH_EXECUTABLE}
                -NoProfile
                -File ${CMAKE_CURRENT_SOURCE_DIR}/native_engine_lock_contract_test.ps1
                -FetchScript ${CMAKE_CURRENT_SOURCE_DIR}/../tools/fetch_ayther_engine.ps1
                -ExistingLock ${CMAKE_CURRENT_SOURCE_DIR}/../dependencies/ayther-engine.lock.json
                -WorkDirectory ${CMAKE_CURRENT_BINARY_DIR}/native-engine-lock-contract
    )
    set_tests_properties(native_engine_lock_contract PROPERTIES LABELS "native;release" TIMEOUT 30)
    add_test(
        NAME native_tessera_mvp_lock
        COMMAND ${AYTHER_PWSH_EXECUTABLE}
                -NoProfile
                -File ${CMAKE_CURRENT_SOURCE_DIR}/../tools/verify_tessera_native_mvp.ps1
                -ValidateOnly
    )
    set_tests_properties(native_tessera_mvp_lock PROPERTIES LABELS "native;release" TIMEOUT 30)
    add_test(
        NAME ayther_engine_lock
        COMMAND ${AYTHER_PWSH_EXECUTABLE}
                -NoProfile
                -File ${CMAKE_CURRENT_SOURCE_DIR}/../tools/bootstrap_ayther_engine.ps1
                -ValidateOnly
    )
    add_test(
        NAME vcpkg_manifest
        COMMAND ${AYTHER_PWSH_EXECUTABLE}
                -NoProfile
                -File ${CMAKE_CURRENT_SOURCE_DIR}/../tools/verify_vcpkg_manifest.ps1
                -Manifest ${CMAKE_CURRENT_SOURCE_DIR}/../vcpkg.json
                -AytherConfig ${Ayther_DIR}/AytherConfig.cmake
    )
    add_test(
        NAME runtime_oot_smoke_contract
        COMMAND ${AYTHER_PWSH_EXECUTABLE}
                -NoProfile
                -File ${CMAKE_CURRENT_SOURCE_DIR}/runtime_oot_smoke_contract_test.ps1
                -SmokeScript ${CMAKE_CURRENT_SOURCE_DIR}/../tools/runtime_oot_smoke.ps1
    )
    # Spec 002, BR-175 prepared locally: the windows-qa job of pull request CI.
    add_test(
        NAME qa_ci_workflow_contract
        COMMAND ${AYTHER_PWSH_EXECUTABLE}
                -NoProfile
                -File ${CMAKE_CURRENT_SOURCE_DIR}/qa_ci_workflow_contract_test.ps1
                -Workflow ${CMAKE_CURRENT_SOURCE_DIR}/../.github/workflows/qa.yml
                -Presets ${CMAKE_CURRENT_SOURCE_DIR}/../CMakePresets.json
    )
    add_test(
        NAME ci_workflow_contract
        COMMAND ${AYTHER_PWSH_EXECUTABLE}
                -NoProfile
                -File ${CMAKE_CURRENT_SOURCE_DIR}/ci_workflow_contract_test.ps1
                -Workflow ${CMAKE_CURRENT_SOURCE_DIR}/../.github/workflows/ci.yml
                -Presets ${CMAKE_CURRENT_SOURCE_DIR}/../CMakePresets.json
                -EngineLock ${CMAKE_CURRENT_SOURCE_DIR}/../dependencies/ayther-engine.lock.json
    )
    add_test(
        NAME security_workflow_contract
        COMMAND ${AYTHER_PWSH_EXECUTABLE}
                -NoProfile
                -File ${CMAKE_CURRENT_SOURCE_DIR}/security_workflow_contract_test.ps1
                -Workflow ${CMAKE_CURRENT_SOURCE_DIR}/../.github/workflows/security.yml
                -Policy ${CMAKE_CURRENT_SOURCE_DIR}/../SECURITY.md
    )
    add_test(
        NAME release_workflow_contract
        COMMAND ${AYTHER_PWSH_EXECUTABLE}
                -NoProfile
                -File ${CMAKE_CURRENT_SOURCE_DIR}/release_workflow_contract_test.ps1
                -Workflow ${CMAKE_CURRENT_SOURCE_DIR}/../.github/workflows/release.yml
                -Project ${CMAKE_CURRENT_SOURCE_DIR}/../CMakeLists.txt
    )
else()
    message(STATUS "pwsh not found; dependency manifest tests disabled")
endif()

add_test(
    NAME windows_toolchain_contract
    COMMAND ${CMAKE_COMMAND}
            "-DTOOLCHAIN_MODULE=${CMAKE_CURRENT_SOURCE_DIR}/../cmake/AytherWindowsToolchain.cmake"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/windows_toolchain_contract_test.cmake"
)
add_test(
    NAME engine_package_contract
    COMMAND ${CMAKE_COMMAND}
            "-DCONTRACT_MODULE=${CMAKE_CURRENT_SOURCE_DIR}/../cmake/AytherEngineCompatibility.cmake"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/engine_package_contract_test.cmake"
)
add_test(
    NAME quality_gate_contract
    COMMAND ${CMAKE_COMMAND}
            "-DRUNTIME_SOURCE_DIR=${CMAKE_CURRENT_SOURCE_DIR}/.."
            -P "${CMAKE_CURRENT_SOURCE_DIR}/quality_gate_contract_test.cmake"
)

# ------------------------------------------------------------------
# runtime_config_tests — MIG-020: Runtime owns its persistence paths.
#
# This target deliberately links neither SDL nor Engine. Path discovery and
# launcher override precedence must remain usable before either is initialized.
# ------------------------------------------------------------------
add_executable(runtime_config_tests
    runtime_config_test.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/runtime_config.cpp
)
target_include_directories(runtime_config_tests PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/../src
)
set_target_properties(runtime_config_tests PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin
)
add_test(
    NAME    runtime_config
    COMMAND runtime_config_tests
    WORKING_DIRECTORY ${CMAKE_BINARY_DIR}/bin
)

# ------------------------------------------------------------------
# status_emitter_tests — MAD-007: one typed JSON protocol boundary.
#
# The C++ oracle fixes event shape and byte escaping. A second CMake test feeds
# every fixture record through CMake's real JSON parser, while the source
# contract prevents protocol framing from leaking back into another source.
# ------------------------------------------------------------------
add_executable(status_emitter_tests
    status_emitter_test.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/status_emitter.cpp
)
target_include_directories(status_emitter_tests PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/../src
)
set_target_properties(status_emitter_tests PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin
)
add_test(
    NAME    status_emitter
    COMMAND status_emitter_tests
    WORKING_DIRECTORY ${CMAKE_BINARY_DIR}/bin
)
# ------------------------------------------------------------------
# pack_probe_tests — spec 002 (contracts.md C5, BR-056): the pure part of the
# pack probe. The Engine adapter is exercised by audio_qa_runtime_pack_probe.
# ------------------------------------------------------------------
add_executable(pack_probe_tests
    pack_probe_test.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/pack_probe.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/status_emitter.cpp
)
target_include_directories(pack_probe_tests PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/../src
)
target_link_libraries(pack_probe_tests PRIVATE ayther_runtime_stb tomlplusplus::tomlplusplus)
set_target_properties(pack_probe_tests PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin
)
add_test(
    NAME    pack_probe
    COMMAND pack_probe_tests
    WORKING_DIRECTORY ${CMAKE_BINARY_DIR}/bin
)
# Spec 002 (BR-157): the QA tools install in their own CPack component.
add_test(
    NAME    qa_component_contract
    COMMAND ${CMAKE_COMMAND}
            -DBUILD_DIR=${CMAKE_BINARY_DIR}
            -DCONFIG=$<CONFIG>
            -DWORK_DIR=${CMAKE_CURRENT_BINARY_DIR}/qa-component/$<CONFIG>
            -P ${CMAKE_CURRENT_SOURCE_DIR}/qa_component_contract_test.cmake
)
set_tests_properties(qa_component_contract PROPERTIES LABELS "qa;install" TIMEOUT 120)
# Spec 002 (BR-118): the QA presets are declared with the QA lock and the GPU tests.
add_test(
    NAME    qa_presets_contract
    COMMAND ${CMAKE_COMMAND}
            -DPRESETS=${CMAKE_CURRENT_SOURCE_DIR}/../CMakePresets.json
            -P ${CMAKE_CURRENT_SOURCE_DIR}/qa_presets_contract_test.cmake
)
add_test(
    NAME    qa_docs_contract
    COMMAND ${CMAKE_COMMAND}
            -DSOURCE_ROOT=${CMAKE_CURRENT_SOURCE_DIR}/..
            -P ${CMAKE_CURRENT_SOURCE_DIR}/qa_docs_contract_test.cmake
)
# Spec 002, BR-174 (RNF-8): the QA bootstrap verifies a published Engine release; the test
# builds its own package and serves it by file URL.
if(WIN32 AND AYTHER_PWSH_EXECUTABLE)
    add_test(
        NAME    qa_engine_release_bootstrap
        COMMAND ${AYTHER_PWSH_EXECUTABLE} -NoProfile
                -File ${CMAKE_CURRENT_SOURCE_DIR}/qa_engine_release_bootstrap_test.ps1
                -Bootstrap ${CMAKE_CURRENT_SOURCE_DIR}/../tools/bootstrap_ayther_engine_qa.ps1
                -WorkDirectory ${CMAKE_CURRENT_BINARY_DIR}/qa-release-bootstrap
    )
    set_tests_properties(qa_engine_release_bootstrap PROPERTIES LABELS "qa;release" TIMEOUT 180)
endif()
add_test(
    NAME    qa_engine_lock_contract
    COMMAND ${CMAKE_COMMAND}
            -DLOCK=${CMAKE_CURRENT_SOURCE_DIR}/../dependencies/ayther-engine.qa.lock.json
            -DBOOTSTRAP=${CMAKE_CURRENT_SOURCE_DIR}/../tools/bootstrap_ayther_engine_qa.ps1
            -P ${CMAKE_CURRENT_SOURCE_DIR}/qa_engine_lock_contract_test.cmake
)
add_test(
    NAME    status_emitter_json
    COMMAND ${CMAKE_COMMAND}
            -DSTATUS_EMITTER_TEST_EXE=$<TARGET_FILE:status_emitter_tests>
            -P ${CMAKE_CURRENT_SOURCE_DIR}/status_emitter_json_test.cmake
)
add_test(
    NAME    status_emitter_source_contract
    COMMAND ${CMAKE_COMMAND}
            -DRUNTIME_SOURCE_DIR=${CMAKE_CURRENT_SOURCE_DIR}/../src
            -P ${CMAKE_CURRENT_SOURCE_DIR}/status_emitter_source_contract_test.cmake
)
add_test(
    NAME protocol_v1_runtime_conformance
    COMMAND ${CMAKE_COMMAND}
            -DSTATUS_EMITTER_TEST_EXE=$<TARGET_FILE:status_emitter_tests>
            -DCONFORMANCE_SCRIPT=${CMAKE_CURRENT_SOURCE_DIR}/protocol_v1_conformance.cmake
            -DOUTPUT_FILE=${CMAKE_CURRENT_BINARY_DIR}/protocol-v1-runtime.jsonl
            -P ${CMAKE_CURRENT_SOURCE_DIR}/protocol_v1_emitter_conformance_test.cmake
)
foreach(fixture IN ITEMS valid-current valid-forward-compatible)
    add_test(
        NAME protocol_v1_${fixture}
        COMMAND ${CMAKE_COMMAND}
                -DINPUT_FILE=${CMAKE_CURRENT_SOURCE_DIR}/protocol-v1/${fixture}.jsonl
                -DEXPECT_VALID=ON
                -P ${CMAKE_CURRENT_SOURCE_DIR}/protocol_v1_conformance.cmake
    )
endforeach()
foreach(fixture IN ITEMS invalid-future-version invalid-missing-field
                         invalid-partial-write)
    add_test(
        NAME protocol_v1_${fixture}
        COMMAND ${CMAKE_COMMAND}
                -DINPUT_FILE=${CMAKE_CURRENT_SOURCE_DIR}/protocol-v1/${fixture}.jsonl
                -DEXPECT_VALID=OFF
                -P ${CMAKE_CURRENT_SOURCE_DIR}/protocol_v1_conformance.cmake
    )
endforeach()

add_executable(runtime_error_tests runtime_error_test.cpp)
target_include_directories(runtime_error_tests PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/../src
)
set_target_properties(runtime_error_tests PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin
)
add_test(
    NAME    runtime_error
    COMMAND runtime_error_tests
    WORKING_DIRECTORY ${CMAKE_BINARY_DIR}/bin
)

# ------------------------------------------------------------------
# runtime_options_tests — MAD-006: strict, typed CLI conversion.
#
# This target is intentionally independent of SDL and Engine. It fixes the
# accepted integer domains and every malformed-input category before startup.
# ------------------------------------------------------------------
# Spec 002, BR-136 (RF-4.5, RF-4.9): SDL window events for the KeyRouter, without GPU.
add_executable(qa_window_events_tests
    qa_window_events_test.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/qa_window_events.cpp
)
target_include_directories(qa_window_events_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../src)
target_link_libraries(qa_window_events_tests PRIVATE ayther_replay_inspection SDL3::SDL3)
set_target_properties(qa_window_events_tests PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)
if(WIN32)
    add_custom_command(TARGET qa_window_events_tests POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "$<TARGET_RUNTIME_DLLS:qa_window_events_tests>"
            "$<TARGET_FILE_DIR:qa_window_events_tests>"
        COMMAND_EXPAND_LISTS VERBATIM)
endif()
add_test(NAME qa_window_events COMMAND qa_window_events_tests)
set_tests_properties(qa_window_events PROPERTIES LABELS "qa;replay_inspection;unit" TIMEOUT 10)

add_executable(runtime_options_tests
    runtime_options_test.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/runtime_options.cpp
)
target_include_directories(runtime_options_tests PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/../src
)
set_target_properties(runtime_options_tests PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin
)
add_test(
    NAME    runtime_options
    COMMAND runtime_options_tests
    WORKING_DIRECTORY ${CMAKE_BINARY_DIR}/bin
)

add_executable(audio_equalizer_tests
    audio_equalizer_test.cpp
)
target_include_directories(audio_equalizer_tests PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/../src
)
set_target_properties(audio_equalizer_tests PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin
)
add_test(
    NAME    audio_equalizer
    COMMAND audio_equalizer_tests
    WORKING_DIRECTORY ${CMAKE_BINARY_DIR}/bin
)

# ------------------------------------------------------------------
# input_map_tests — Play's --input-map contract and pure input folding.
#
# The TOML is parsed once at startup into SDL enums. The tests need no window,
# initialized SDL subsystem, physical controller, or running core.
# ------------------------------------------------------------------
add_executable(input_map_tests
    input_map_test.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/input_map.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/game_input.cpp
)
target_include_directories(input_map_tests PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/../src
)
target_link_libraries(input_map_tests PRIVATE
    Ayther::engine
    SDL3::SDL3
    tomlplusplus::tomlplusplus
)
set_target_properties(input_map_tests PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin
)
add_test(
    NAME    input_map
    COMMAND input_map_tests
    WORKING_DIRECTORY ${CMAKE_BINARY_DIR}/bin
)
# resume_gate_tests — the press that closes the pause menu stays out of the game.
# Pure folding over MappedInputState: no window, no SDL subsystem, no controller.
# ------------------------------------------------------------------
add_executable(resume_gate_tests
    resume_gate_test.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/input_map.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/game_input.cpp
)
target_include_directories(resume_gate_tests PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/../src
)
target_link_libraries(resume_gate_tests PRIVATE
    Ayther::engine
    SDL3::SDL3
    tomlplusplus::tomlplusplus
)
set_target_properties(resume_gate_tests PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin
)
add_test(
    NAME    resume_gate
    COMMAND resume_gate_tests
    WORKING_DIRECTORY ${CMAKE_BINARY_DIR}/bin
)
add_test(
    NAME    input_map_cli
    COMMAND ${CMAKE_COMMAND}
            -DRUNTIME_EXE=$<TARGET_FILE:ayther_runtime>
            -DTEST_DIR=${CMAKE_CURRENT_BINARY_DIR}/input-map-cli
            -P ${CMAKE_CURRENT_SOURCE_DIR}/input_map_cli_test.cmake
)
add_test(
    NAME    main_decomposition_contract
    COMMAND ${CMAKE_COMMAND}
            -DMAIN_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/../src/main.cpp
            -P ${CMAKE_CURRENT_SOURCE_DIR}/main_decomposition_test.cmake
)
add_test(
    NAME presentation_controller_contract
    COMMAND ${CMAKE_COMMAND}
            -DCONTROLLER_HEADER=${CMAKE_CURRENT_SOURCE_DIR}/../src/presentation_controller.h
            -DAPPLICATION_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/../src/runtime_application.cpp
            -P ${CMAKE_CURRENT_SOURCE_DIR}/presentation_controller_contract_test.cmake
)
add_test(
    NAME    cli_errors
    COMMAND ${CMAKE_COMMAND}
            -DRUNTIME_EXE=$<TARGET_FILE:ayther_runtime>
            -P ${CMAKE_CURRENT_SOURCE_DIR}/cli_error_test.cmake
)
# Spec 008 (TP-304.4): exit 65 for a state of another emulator generation,
# with the deterministic test core the Engine package ships.
get_filename_component(_ayther_engine_prefix "${Ayther_DIR}/../../.." ABSOLUTE)
add_test(
    NAME    state_generation_mismatch
    COMMAND ${CMAKE_COMMAND}
            -DRUNTIME_EXE=$<TARGET_FILE:ayther_runtime>
            -DTEST_CORE=${_ayther_engine_prefix}/share/ayther/probe-vectors/ayther_test_core${CMAKE_SHARED_LIBRARY_SUFFIX}
            -DSTATE_FIXTURE=${CMAKE_CURRENT_SOURCE_DIR}/fixtures/state-v2-tessera.bin
            -DWORK_DIR=${CMAKE_CURRENT_BINARY_DIR}/state-generation
            -P ${CMAKE_CURRENT_SOURCE_DIR}/state_generation_test.cmake
)
set_tests_properties(state_generation_mismatch PROPERTIES
    SKIP_RETURN_CODE 77
    ENVIRONMENT "SDL_VIDEODRIVER=dummy;SDL_AUDIODRIVER=dummy")
add_test(
    NAME    runtime_package_smoke
    COMMAND ${CMAKE_COMMAND}
            -DRUNTIME_EXE=$<TARGET_FILE:ayther_runtime>
            -DBUILD_DIR=${CMAKE_BINARY_DIR}
            -DINSTALL_CONFIG=$<CONFIG>
            -DSMOKE_DIR=${CMAKE_CURRENT_BINARY_DIR}/runtime-package-smoke
            -P ${CMAKE_CURRENT_SOURCE_DIR}/runtime_package_smoke_test.cmake
)
add_test(
    NAME    protocol_negotiation
    COMMAND ${CMAKE_COMMAND}
            -DRUNTIME_EXE=$<TARGET_FILE:ayther_runtime>
            -P ${CMAKE_CURRENT_SOURCE_DIR}/protocol_negotiation_test.cmake
)

# ------------------------------------------------------------------
# output_profile_tests — MIG-021: Runtime-owned presentation policy.
#
# Profiles, scaling geometry, filtering, and shader mixing are pure window
# policy. This target links neither Engine nor Vulkan and must stay that way.
# ------------------------------------------------------------------
add_executable(output_profile_tests output_profile_test.cpp)
target_include_directories(output_profile_tests PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/../src
)
set_target_properties(output_profile_tests PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin
)
add_test(
    NAME    output_profile
    COMMAND output_profile_tests
    WORKING_DIRECTORY ${CMAKE_BINARY_DIR}/bin
)

# ------------------------------------------------------------------
# player_config_tests — #299: la config del jugador, por juego+pack.
#
# El panel in-game necesita ventana, gamepad y Vulkan; esto fija lo
# que decide si la configuracion sirve — la clave, y la distincion
# entre «apago todo» y «nunca toco nada», que un 0 no puede codificar
# y que decide si el juego arranca remasterizado.
# ------------------------------------------------------------------
add_executable(player_config_tests
    player_config_test.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/player_config.cpp
)
target_include_directories(player_config_tests PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/../src
)
set_target_properties(player_config_tests PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin
)
add_test(
    NAME    player_config
    COMMAND player_config_tests
    WORKING_DIRECTORY ${CMAKE_BINARY_DIR}/bin
)

# ------------------------------------------------------------------
# split_geometry_tests — #298: donde cae cada mitad de la comparacion.
#
# Header-only y sin Vulkan: es la parte del split que se equivoca
# (mitades corridas, divisor invertido, regiones de ancho 0 que Vulkan
# rechaza y se ven como pantalla negra sin mensaje). Con la GPU adentro
# no se comprobaria nunca.
# ------------------------------------------------------------------
add_executable(split_geometry_tests split_geometry_test.cpp)
target_include_directories(split_geometry_tests PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/../src
)
set_target_properties(split_geometry_tests PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin
)
add_test(
    NAME    split_geometry
    COMMAND split_geometry_tests
    WORKING_DIRECTORY ${CMAKE_BINARY_DIR}/bin
)

# ------------------------------------------------------------------
# capture_tests — #300: la captura comparativa sincronizada.
#
# El «mismo frame logico» lo sostiene el diseño (las tres imagenes
# salen de un FrameView que export_frame no avanza), no un assert.
# Acá se fija lo que se equivoca: que pixel viene de cual, y que la
# metadata NO lleve material protegido.
#
# Este ejecutable es también el oráculo de enlace de MIG-030: no enlaza
# Ayther::engine, por lo que `capture.cpp` debe aportar stbi_write_png.
# ------------------------------------------------------------------
add_executable(capture_tests
    capture_test.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/capture.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/capture_service.cpp
)
target_include_directories(capture_tests PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/../src
)
target_link_libraries(capture_tests PRIVATE ayther_runtime_stb)
set_target_properties(capture_tests PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin
)
add_test(
    NAME    capture
    COMMAND capture_tests
    WORKING_DIRECTORY ${CMAKE_BINARY_DIR}/bin
)

add_executable(save_state_store_tests
    save_state_store_test.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/save_state_store.cpp
)
target_include_directories(save_state_store_tests PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/../src
)
set_target_properties(save_state_store_tests PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin
)
add_test(
    NAME    save_state_store
    COMMAND save_state_store_tests
    WORKING_DIRECTORY ${CMAKE_BINARY_DIR}/bin
)

# ------------------------------------------------------------------
# pack_layers_tests — #561: el runtime arma el stack de Acetatos del pack.
#
# El defecto no era un calculo: era que NADIE llamaba. Por eso el primer
# caso es el del defecto (el stack por defecto no tiene ni una Custom) y
# el determinismo del flicker/animacion se llama fuera de orden.
# ------------------------------------------------------------------
add_executable(pack_layers_tests
    pack_layers_test.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/pack_layers.cpp
)
target_include_directories(pack_layers_tests PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/../src
)
target_link_libraries(pack_layers_tests PRIVATE Ayther::engine)
set_target_properties(pack_layers_tests PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin
)
add_test(
    NAME    pack_layers
    COMMAND pack_layers_tests
    WORKING_DIRECTORY ${CMAKE_BINARY_DIR}/bin
)

# ------------------------------------------------------------------
# diagnostics_tests — #302: el asistente de diagnostico.
#
# La MEDICION necesita SDL y una GPU; la DECISION es pura y es la que
# se equivoca — un orden de reglas mal puesto recomienda CRT en un
# equipo que no llega, o pixel-perfect donde la imagen queda diminuta.
# ------------------------------------------------------------------
add_executable(diagnostics_tests
    diagnostics_test.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/diagnostics.cpp
)
target_include_directories(diagnostics_tests PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/../src
)
set_target_properties(diagnostics_tests PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin
)
add_test(
    NAME    diagnostics
    COMMAND diagnostics_tests
    WORKING_DIRECTORY ${CMAKE_BINARY_DIR}/bin
)

add_executable(audio_diagnostic_tests
    audio_diagnostic_test.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/audio_diagnostic.cpp
)
target_include_directories(audio_diagnostic_tests PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/../src
)
set_target_properties(audio_diagnostic_tests PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin
)
add_test(
    NAME    audio_diagnostic
    COMMAND audio_diagnostic_tests
    WORKING_DIRECTORY ${CMAKE_BINARY_DIR}/bin
)

add_executable(sonic_telemetry_tests
    sonic_telemetry_test.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/sonic_telemetry.cpp
)
target_include_directories(sonic_telemetry_tests PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/../src
)
set_target_properties(sonic_telemetry_tests PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin
)
add_test(
    NAME    sonic_telemetry
    COMMAND sonic_telemetry_tests
    WORKING_DIRECTORY ${CMAKE_BINARY_DIR}/bin
)

# ------------------------------------------------------------------
# version_info_tests — MIG-001: versiones de Runtime y Engine.
#
# Runtime sale de la versión de proyecto configurada por CMake; Engine se
# consulta al artefacto enlazado. Este oráculo evita que UI o logs vuelvan a
# fijar a mano una versión histórica.
# ------------------------------------------------------------------
add_executable(version_info_tests version_info_test.cpp)
target_include_directories(version_info_tests PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/../src
    ${AYTHER_RUNTIME_GENERATED_DIR}
)
target_link_libraries(version_info_tests PRIVATE Ayther::engine)
set_target_properties(version_info_tests PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin
)
add_test(
    NAME    version_info
    COMMAND version_info_tests
    WORKING_DIRECTORY ${CMAKE_BINARY_DIR}/bin
)

add_executable(music_sequence_runtime_tests music_sequence_runtime_test.cpp)
target_include_directories(music_sequence_runtime_tests PRIVATE ../src)
target_link_libraries(music_sequence_runtime_tests PRIVATE Ayther::engine)
set_target_properties(music_sequence_runtime_tests PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)
add_test(NAME music_sequence_runtime COMMAND music_sequence_runtime_tests)

add_executable(music_state_snapshot_tests
    music_state_snapshot_test.cpp
)
target_include_directories(music_state_snapshot_tests PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/../src
)
target_link_libraries(music_state_snapshot_tests PRIVATE Ayther::engine)
set_target_properties(music_state_snapshot_tests PROPERTIES
    CXX_STANDARD 20
    CXX_STANDARD_REQUIRED ON
    CXX_EXTENSIONS OFF
)
add_test(NAME music_state_snapshot COMMAND music_state_snapshot_tests)

add_executable(music_state_bundle_store_tests
    music_state_bundle_store_test.cpp
)
target_include_directories(music_state_bundle_store_tests PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/../src
)
set_target_properties(music_state_bundle_store_tests PROPERTIES
    CXX_STANDARD 20
    CXX_STANDARD_REQUIRED ON
    CXX_EXTENSIONS OFF
)
add_test(NAME music_state_bundle_store COMMAND music_state_bundle_store_tests)

add_executable(music_restore_preparation_tests music_restore_preparation_test.cpp)
target_include_directories(music_restore_preparation_tests PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/../src)
set_target_properties(music_restore_preparation_tests PROPERTIES
    CXX_STANDARD 20 CXX_STANDARD_REQUIRED ON CXX_EXTENSIONS OFF)
add_test(NAME music_restore_preparation COMMAND music_restore_preparation_tests)

add_executable(music_restore_classification_tests music_restore_classification_test.cpp)
target_include_directories(music_restore_classification_tests PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/../src)
set_target_properties(music_restore_classification_tests PROPERTIES
    CXX_STANDARD 20 CXX_STANDARD_REQUIRED ON CXX_EXTENSIONS OFF)
add_test(NAME music_restore_classification COMMAND music_restore_classification_tests)

add_executable(music_backend_drain_tests music_backend_drain_test.cpp)
target_include_directories(music_backend_drain_tests PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/../src)
set_target_properties(music_backend_drain_tests PROPERTIES
    CXX_STANDARD 20 CXX_STANDARD_REQUIRED ON CXX_EXTENSIONS OFF)
add_test(NAME music_backend_drain COMMAND music_backend_drain_tests)

add_executable(music_restore_transaction_tests music_restore_transaction_test.cpp)
target_include_directories(music_restore_transaction_tests PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/../src)
set_target_properties(music_restore_transaction_tests PROPERTIES
    CXX_STANDARD 20 CXX_STANDARD_REQUIRED ON CXX_EXTENSIONS OFF)
add_test(NAME music_restore_transaction COMMAND music_restore_transaction_tests)

add_executable(music_restore_recovery_tests music_restore_recovery_test.cpp)
target_include_directories(music_restore_recovery_tests PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/../src)
set_target_properties(music_restore_recovery_tests PROPERTIES
    CXX_STANDARD 20 CXX_STANDARD_REQUIRED ON CXX_EXTENSIONS OFF)
add_test(NAME music_restore_recovery COMMAND music_restore_recovery_tests)

add_executable(music_restore_budget_tests music_restore_budget_test.cpp)
target_include_directories(music_restore_budget_tests PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/../src)
set_target_properties(music_restore_budget_tests PROPERTIES
    CXX_STANDARD 20 CXX_STANDARD_REQUIRED ON CXX_EXTENSIONS OFF)
add_test(NAME music_restore_budget COMMAND music_restore_budget_tests)

add_executable(music_restore_position_tests music_restore_position_test.cpp)
target_include_directories(music_restore_position_tests PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/../src)
set_target_properties(music_restore_position_tests PROPERTIES
    CXX_STANDARD 20 CXX_STANDARD_REQUIRED ON CXX_EXTENSIONS OFF)
add_test(NAME music_restore_position COMMAND music_restore_position_tests)

add_executable(music_discontinuity_tests music_discontinuity_test.cpp)
target_include_directories(music_discontinuity_tests PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/../src)
set_target_properties(music_discontinuity_tests PROPERTIES
    CXX_STANDARD 20 CXX_STANDARD_REQUIRED ON CXX_EXTENSIONS OFF)
add_test(NAME music_discontinuity COMMAND music_discontinuity_tests)

add_executable(music_pcm_backend_tests music_pcm_backend_test.cpp)
target_include_directories(music_pcm_backend_tests PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/../src)
set_target_properties(music_pcm_backend_tests PROPERTIES
    CXX_STANDARD 20 CXX_STANDARD_REQUIRED ON CXX_EXTENSIONS OFF)
add_test(NAME music_pcm_backend COMMAND music_pcm_backend_tests)

add_executable(music_rf18_trace_tests music_rf18_trace_test.cpp)
target_include_directories(music_rf18_trace_tests PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/../src)
set_target_properties(music_rf18_trace_tests PROPERTIES
    CXX_STANDARD 20 CXX_STANDARD_REQUIRED ON CXX_EXTENSIONS OFF)
add_test(NAME music_rf18_trace COMMAND music_rf18_trace_tests)

add_executable(music_evidence_bundle_tests music_evidence_bundle_test.cpp)
target_include_directories(music_evidence_bundle_tests PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/../src)
set_target_properties(music_evidence_bundle_tests PROPERTIES
    CXX_STANDARD 20 CXX_STANDARD_REQUIRED ON CXX_EXTENSIONS OFF)
add_test(NAME music_evidence_bundle COMMAND music_evidence_bundle_tests)

add_executable(music_warning_tests music_warning_test.cpp)
target_include_directories(music_warning_tests PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/../src)
set_target_properties(music_warning_tests PROPERTIES
    CXX_STANDARD 20 CXX_STANDARD_REQUIRED ON CXX_EXTENSIONS OFF)
add_test(NAME music_warning COMMAND music_warning_tests)

add_executable(music_three_consumer_semantics_tests
    music_three_consumer_semantics_test.cpp)
target_include_directories(music_three_consumer_semantics_tests PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/../src
    ${CMAKE_CURRENT_SOURCE_DIR}/fixtures/lab)
target_link_libraries(music_three_consumer_semantics_tests PRIVATE Ayther::engine)
set_target_properties(music_three_consumer_semantics_tests PROPERTIES
    CXX_STANDARD 20 CXX_STANDARD_REQUIRED ON CXX_EXTENSIONS OFF)
add_test(NAME music_three_consumer_semantics
    COMMAND music_three_consumer_semantics_tests)

add_executable(music_product_flow_tests music_product_flow_test.cpp)
target_include_directories(music_product_flow_tests PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/../src)
set_target_properties(music_product_flow_tests PROPERTIES
    CXX_STANDARD 20 CXX_STANDARD_REQUIRED ON CXX_EXTENSIONS OFF)
add_test(NAME music_product_flow COMMAND music_product_flow_tests)
set_tests_properties(music_sequence_runtime PROPERTIES
    LABELS "unit;audio;contract" TIMEOUT 30)

# ------------------------------------------------------------------
# core_probe_api_tests — MIG-022: installed public Engine probe facade.
#
# This test remains buildable while other private-header migrations keep the
# complete Runtime executable from compiling against the narrowed package.
# ------------------------------------------------------------------
add_executable(core_probe_api_tests core_probe_api_test.cpp)
target_link_libraries(core_probe_api_tests PRIVATE Ayther::engine)
target_compile_definitions(core_probe_api_tests PRIVATE
    AYTHER_MISSING_CORE_PATH="${CMAKE_CURRENT_BINARY_DIR}/missing-core")
set_target_properties(core_probe_api_tests PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin
)
add_test(
    NAME    core_probe_api
    COMMAND core_probe_api_tests
    WORKING_DIRECTORY ${CMAKE_BINARY_DIR}/bin
)

# ------------------------------------------------------------------
# pack_api_contract_tests — MIG-027: typed core/pack/watcher boundary.
#
# Compiles only against the installed Engine target. No raw C FFI header or
# opaque core handle is visible to this Runtime consumer.
# ------------------------------------------------------------------
add_executable(pack_api_contract_tests pack_api_contract_test.cpp)
target_link_libraries(pack_api_contract_tests PRIVATE Ayther::engine)
set_target_properties(pack_api_contract_tests PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin
)
add_test(
    NAME    pack_api_contract
    COMMAND pack_api_contract_tests
    WORKING_DIRECTORY ${CMAKE_BINARY_DIR}/bin
)

# ------------------------------------------------------------------
# input_api_contract_tests — public normalized joypad boundary.
#
# The Runtime maps SDL state to this value type and does not include Engine's
# Libretro implementation header.
# ------------------------------------------------------------------
add_executable(input_api_contract_tests
    input_api_contract_test.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/input_map.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/game_input.cpp
)
target_include_directories(input_api_contract_tests PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/../src
)
target_link_libraries(input_api_contract_tests PRIVATE
    Ayther::engine
    SDL3::SDL3
    tomlplusplus::tomlplusplus
)
set_target_properties(input_api_contract_tests PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin
)
add_test(
    NAME    input_api_contract
    COMMAND input_api_contract_tests
    WORKING_DIRECTORY ${CMAKE_BINARY_DIR}/bin
)

# ------------------------------------------------------------------
# render_image_view_api_tests — MIG-024: public Vulkan image handoff.
#
# It compiles only against the installed Ayther::engine target so Vulkan's
# public include/link requirements and the value contract are both exercised.
# ------------------------------------------------------------------
add_executable(render_image_view_api_tests render_image_view_api_test.cpp)
target_link_libraries(render_image_view_api_tests PRIVATE Ayther::engine)
set_target_properties(render_image_view_api_tests PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin
)
add_test(
    NAME    render_image_view_api
    COMMAND render_image_view_api_tests
    WORKING_DIRECTORY ${CMAKE_BINARY_DIR}/bin
)

# ------------------------------------------------------------------
# vulkan_result_tests — MAD-008: checked and injectable Vulkan calls.
# ------------------------------------------------------------------
add_executable(vulkan_result_tests
    vulkan_result_test.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/vulkan_backend/vk_result.cpp
)
target_include_directories(vulkan_result_tests PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/../src
)
target_link_libraries(vulkan_result_tests PRIVATE Vulkan::Vulkan)
set_target_properties(vulkan_result_tests PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin
)
add_test(
    NAME    vulkan_result
    COMMAND vulkan_result_tests
    WORKING_DIRECTORY ${CMAKE_BINARY_DIR}/bin
)
add_test(
    NAME    vulkan_result_source_contract
    COMMAND ${CMAKE_COMMAND}
            -DRUNTIME_SOURCE_DIR=${CMAKE_CURRENT_SOURCE_DIR}/../src
            -P ${CMAKE_CURRENT_SOURCE_DIR}/vulkan_result_source_contract_test.cmake
)

add_executable(spirv_file_tests
    spirv_file_test.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/vulkan_backend/spirv_file.cpp
)
target_include_directories(spirv_file_tests PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/../src
)
set_target_properties(spirv_file_tests PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin
)
add_test(
    NAME    spirv_file
    COMMAND spirv_file_tests
    WORKING_DIRECTORY ${CMAKE_BINARY_DIR}/bin
)

# ------------------------------------------------------------------
# vulkan_context_tests — MIG-025: Runtime owns Vulkan device lifetime.
#
# Its default mode needs no window or GPU. It compiles the real implementation,
# checks the ownership type, and exercises empty/idempotent teardown. The
# explicit `--gpu` mode also validates real SDL surface/device creation.
# ------------------------------------------------------------------
add_executable(vulkan_context_tests
    vulkan_context_test.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/vulkan_backend/vk_result.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/vulkan_backend/vulkan_calls.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/vulkan_backend/vk_context.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/vulkan_backend/vk_swapchain.cpp
)
target_include_directories(vulkan_context_tests PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/../src
)
target_compile_definitions(vulkan_context_tests PRIVATE
    VMA_STATIC_VULKAN_FUNCTIONS=1
    VMA_DYNAMIC_VULKAN_FUNCTIONS=0
    AYTHER_FORCE_VULKAN_VALIDATION=1
)
target_link_libraries(vulkan_context_tests PRIVATE
    Ayther::engine
    SDL3::SDL3
    Vulkan::Vulkan
    GPUOpen::VulkanMemoryAllocator
    vk-bootstrap::vk-bootstrap
)
set_target_properties(vulkan_context_tests PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin
)
add_test(
    NAME    vulkan_context
    COMMAND vulkan_context_tests
    WORKING_DIRECTORY ${CMAKE_BINARY_DIR}/bin
)
if(AYTHER_ENABLE_GPU_TESTS)
    add_test(
        NAME    vulkan_gpu_smoke
        COMMAND vulkan_context_tests --gpu
        WORKING_DIRECTORY ${CMAKE_BINARY_DIR}/bin
    )
    set_tests_properties(vulkan_gpu_smoke PROPERTIES
        LABELS "gpu;vulkan"
        SKIP_RETURN_CODE 77
        TIMEOUT 30
    )
endif()

# ------------------------------------------------------------------
# vulkan_presentation_contract_tests — MIG-025 integration boundary.
#
# Compile and link Runtime's swapchain, present, postprocess, and ImGui overlay
# without main.cpp or any Engine-private include path.
# ------------------------------------------------------------------
add_executable(vulkan_presentation_contract_tests
    vulkan_presentation_test.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/player_overlay.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/vulkan_backend/spirv_file.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/vulkan_backend/vk_result.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/vulkan_backend/vulkan_calls.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/vulkan_backend/vk_context.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/vulkan_backend/vk_swapchain.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/vulkan_backend/vk_present.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/vulkan_backend/vk_postprocess.cpp
)
target_include_directories(vulkan_presentation_contract_tests PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/../src
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/vulkan_backend
)
target_compile_definitions(vulkan_presentation_contract_tests PRIVATE
    VMA_STATIC_VULKAN_FUNCTIONS=1
    VMA_DYNAMIC_VULKAN_FUNCTIONS=0
)
target_link_libraries(vulkan_presentation_contract_tests PRIVATE
    Ayther::engine
    SDL3::SDL3
    Vulkan::Vulkan
    GPUOpen::VulkanMemoryAllocator
    vk-bootstrap::vk-bootstrap
    imgui::imgui
)
set_target_properties(vulkan_presentation_contract_tests PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin
)
add_test(
    NAME    vulkan_presentation_contract
    COMMAND vulkan_presentation_contract_tests
    WORKING_DIRECTORY ${CMAKE_BINARY_DIR}/bin
)

add_executable(vulkan_failure_injection_tests
    vulkan_failure_injection_test.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/vulkan_backend/spirv_file.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/vulkan_backend/vk_result.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/vulkan_backend/vulkan_calls.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/vulkan_backend/vk_context.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/vulkan_backend/vk_swapchain.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/vulkan_backend/vk_postprocess.cpp
)
target_include_directories(vulkan_failure_injection_tests PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/../src
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/vulkan_backend
)
target_compile_definitions(vulkan_failure_injection_tests PRIVATE
    VMA_STATIC_VULKAN_FUNCTIONS=1
    VMA_DYNAMIC_VULKAN_FUNCTIONS=0
    AYTHER_TEST_VERT_SPV="${CMAKE_CURRENT_SOURCE_DIR}/../src/vulkan_backend/shaders/postprocess.vert.spv"
    AYTHER_TEST_FRAG_SPV="${CMAKE_CURRENT_SOURCE_DIR}/../src/vulkan_backend/shaders/postprocess.frag.spv"
)
target_link_libraries(vulkan_failure_injection_tests PRIVATE
    Ayther::engine
    SDL3::SDL3
    Vulkan::Vulkan
    GPUOpen::VulkanMemoryAllocator
    vk-bootstrap::vk-bootstrap
)
set_target_properties(vulkan_failure_injection_tests PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin
)
add_test(
    NAME    vulkan_failure_injection
    COMMAND vulkan_failure_injection_tests
    WORKING_DIRECTORY ${CMAKE_BINARY_DIR}/bin
)

if(AYTHER_ENABLE_FUZZING)
    add_executable(runtime_fuzz
        runtime_fuzz.cpp
        ${CMAKE_CURRENT_SOURCE_DIR}/../src/runtime_options.cpp
        ${CMAKE_CURRENT_SOURCE_DIR}/../src/player_config.cpp
        ${CMAKE_CURRENT_SOURCE_DIR}/../src/status_emitter.cpp
        ${CMAKE_CURRENT_SOURCE_DIR}/../src/capture.cpp
        ${CMAKE_CURRENT_SOURCE_DIR}/../src/vulkan_backend/spirv_file.cpp
    )
    target_include_directories(runtime_fuzz PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/../src
    )
    target_link_libraries(runtime_fuzz PRIVATE ayther_runtime_stb)
    target_compile_options(runtime_fuzz PRIVATE -fsanitize=fuzzer)
    target_link_options(runtime_fuzz PRIVATE -fsanitize=fuzzer)
    set_target_properties(runtime_fuzz PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin
    )
    add_test(
        NAME runtime_fuzz_smoke
        COMMAND runtime_fuzz
                -runs=1000
                -max_len=4096
                ${CMAKE_CURRENT_SOURCE_DIR}/fuzz_corpus
    )
    set_tests_properties(runtime_fuzz_smoke PROPERTIES
        LABELS "fuzz;sanitizer"
        TIMEOUT 30
    )
endif()

# ------------------------------------------------------------------
# probe_core — #589: el sondeo de cores que consume Play.
#
# Corre el binario del runtime en vez de compilar fuentes: lo que se
# prueba es el CONTRATO de linea de comandos (codigo de salida + una
# linea AYTHER_STATUS), que es exactamente lo que Play ve. Un test que
# llamara a CoreProbe directo pasaria en verde con el contrato roto.
#
# Both shared-library fixtures are built locally and are portable across the
# Windows and Linux CI jobs. The positive fixture exports exactly the two C ABI
# symbols required by CoreProbe; the negative fixture is loadable but exports
# neither of them.
# ------------------------------------------------------------------
add_library(synthetic_libretro_core SHARED synthetic_libretro_core.cpp)
target_compile_definitions(synthetic_libretro_core PRIVATE
    AYTHER_SYNTHETIC_CORE_BUILD)
target_include_directories(synthetic_libretro_core PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}")
target_compile_features(synthetic_libretro_core PRIVATE cxx_std_20)
set_target_properties(synthetic_libretro_core PROPERTIES CXX_EXTENSIONS OFF)
if(AYTHER_CLANG_TIDY_COMMAND)
    set_target_properties(synthetic_libretro_core PROPERTIES
        CXX_CLANG_TIDY "${AYTHER_CLANG_TIDY_COMMAND}")
endif()
if(MSVC)
    target_compile_options(synthetic_libretro_core PRIVATE
        /W4 /WX /permissive- /EHsc)
else()
    target_compile_options(synthetic_libretro_core PRIVATE
        -Wall -Wextra -Wpedantic -Werror)
endif()
add_library(non_libretro_library SHARED non_libretro_library.cpp)
set_target_properties(
    synthetic_libretro_core
    non_libretro_library
    PROPERTIES
        CXX_VISIBILITY_PRESET hidden
        VISIBILITY_INLINES_HIDDEN YES
)
add_test(
    NAME    probe_core
    COMMAND ${CMAKE_COMMAND}
            "-DRUNTIME_EXE=$<TARGET_FILE:ayther_runtime>"
            "-DCORE_DLL=$<TARGET_FILE:synthetic_libretro_core>"
            "-DNON_CORE_DLL=$<TARGET_FILE:non_libretro_library>"
            "-DROM_FILE=${CMAKE_CURRENT_SOURCE_DIR}/audio_qa/fixtures/public-synthetic.aytest"
            "-DPROBE_VECTORS_DIR=${_ayther_engine_prefix}/share/ayther/probe-vectors"
            "-DLIBRARY_SUFFIX=${CMAKE_SHARED_LIBRARY_SUFFIX}"
            -P ${CMAKE_CURRENT_SOURCE_DIR}/probe_core_test.cmake
)

add_subdirectory(audio_qa)
add_subdirectory(replay_inspection)

if(AYTHER_ENABLE_TESSERA_NATIVE)
set(AYTHER_TESSERA_TEST_FIXTURE_DIR "" CACHE PATH
    "Locally generated Tessera/Engine fixtures, outside the source checkout")
if(NOT EXISTS "${AYTHER_TESSERA_TEST_FIXTURE_DIR}/fx03/fx03_rom.md"
        OR NOT EXISTS "${AYTHER_TESSERA_TEST_FIXTURE_DIR}/fx03/fx03.ay"
        OR NOT EXISTS "${AYTHER_TESSERA_TEST_FIXTURE_DIR}/fx02/program.md")
    message(FATAL_ERROR "Generate native fixtures before configuring Runtime tests")
endif()
add_executable(tessera_runtime_test tessera_runtime_test.cpp)
set_target_properties(tessera_runtime_test PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)
add_test(NAME tessera_runtime_native_headless
    COMMAND tessera_runtime_test
        "$<TARGET_FILE:ayther_runtime>"
        "${AYTHER_TESSERA_TEST_FIXTURE_DIR}/fx03/fx03_rom.md"
        "${AYTHER_TESSERA_TEST_FIXTURE_DIR}/fx03/fx03.ay"
        "${AYTHER_TESSERA_TEST_FIXTURE_DIR}/fx03/trust.toml")
set_tests_properties(tessera_runtime_native_headless PROPERTIES
    LABELS "integration;tessera;FX-03" TIMEOUT 45)
# Spec 008 (TP-304.2): the live SDL gamepad drives the Tessera session through
# GameInput and set_input, as the Runtime loop does. A virtual gamepad stands
# in for the controller: no window, no hardware.
add_executable(tessera_live_input_tests
    tessera_live_input_test.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/input_map.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/game_input.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/native_session_config.cpp)
target_include_directories(tessera_live_input_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../src)
target_link_libraries(tessera_live_input_tests PRIVATE
    Ayther::engine SDL3::SDL3 tomlplusplus::tomlplusplus)
set_target_properties(tessera_live_input_tests PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)
add_test(NAME tessera_runtime_live_input
    COMMAND tessera_live_input_tests "${AYTHER_TESSERA_TEST_FIXTURE_DIR}/fx02/program.md"
    WORKING_DIRECTORY ${CMAKE_BINARY_DIR}/bin)
set_tests_properties(tessera_runtime_live_input PROPERTIES
    LABELS "integration;tessera;FX-02;input" TIMEOUT 60)
if(AYTHER_ENABLE_GPU_TESTS)
    # Spec 008 (TP-304.3): shaders, no shaders and hd_compose with F12 capture.
    add_test(NAME tessera_runtime_present
        COMMAND tessera_runtime_test --present
            "$<TARGET_FILE:ayther_runtime>"
            "${AYTHER_TESSERA_TEST_FIXTURE_DIR}/fx02/program.md")
    set_tests_properties(tessera_runtime_present PROPERTIES
        LABELS "integration;tessera;FX-02;gpu" TIMEOUT 120)
    # Spec 008 (TP-304.6): a pack baked with gpgx on FX-03, played with Tessera.
    # The pack comes from the Engine's parity_bench (`cross-pack bake
    # --provider libretro --core <gpgx> --rom fx03_rom.md --frames 60`), so the
    # directory is local, like the rest of the native fixtures.
    set(AYTHER_TESSERA_CROSS_PACK_DIR "" CACHE PATH
        "Directory with gpgx.ay and gpgx.toml baked by parity_bench cross-pack")
    set(AYTHER_TESSERA_GPGX_CORE "" CACHE FILEPATH
        "Optional gpgx fork core for the reference run of tessera_runtime_pack")
    if(EXISTS "${AYTHER_TESSERA_CROSS_PACK_DIR}/gpgx.ay")
        add_test(NAME tessera_runtime_pack
            COMMAND tessera_runtime_test --cross-pack
                "$<TARGET_FILE:ayther_runtime>"
                "${AYTHER_TESSERA_TEST_FIXTURE_DIR}/fx03/fx03_rom.md"
                "${AYTHER_TESSERA_CROSS_PACK_DIR}/gpgx.ay"
                "${AYTHER_TESSERA_CROSS_PACK_DIR}/gpgx.toml"
                ${AYTHER_TESSERA_GPGX_CORE})
        set_tests_properties(tessera_runtime_pack PROPERTIES
            LABELS "integration;tessera;FX-03;gpu;pack" TIMEOUT 120)
    endif()
    add_test(NAME tessera_runtime_active_audio
        COMMAND tessera_runtime_test --active-audio
            "$<TARGET_FILE:ayther_runtime>"
            "${AYTHER_TESSERA_TEST_FIXTURE_DIR}/fx02/program.md")
    set_tests_properties(tessera_runtime_active_audio PROPERTIES
        LABELS "integration;tessera;FX-02;audio" TIMEOUT 120)
    add_test(NAME tessera_runtime_phase7
        COMMAND tessera_runtime_test --phase7-product
            "$<TARGET_FILE:ayther_runtime>"
            "${AYTHER_TESSERA_TEST_FIXTURE_DIR}/fx03/fx03_rom.md"
            "${AYTHER_TESSERA_TEST_FIXTURE_DIR}/fx03/fx03.ay"
            "${AYTHER_TESSERA_TEST_FIXTURE_DIR}/fx03/trust.toml")
    set_tests_properties(tessera_runtime_phase7 PROPERTIES
        LABELS "integration;tessera;phase7;audio" TIMEOUT 180)
    add_test(NAME tessera_runtime_gpu_audio
        COMMAND tessera_runtime_test
            "$<TARGET_FILE:ayther_runtime>"
            "${AYTHER_TESSERA_TEST_FIXTURE_DIR}/fx03/fx03_rom.md"
            "${AYTHER_TESSERA_TEST_FIXTURE_DIR}/fx03/fx03.ay"
            "${AYTHER_TESSERA_TEST_FIXTURE_DIR}/fx03/trust.toml"
            --device)
    set_tests_properties(tessera_runtime_gpu_audio PROPERTIES
        LABELS "integration;tessera;FX-03;gpu;audio" TIMEOUT 120)
endif()
endif()
