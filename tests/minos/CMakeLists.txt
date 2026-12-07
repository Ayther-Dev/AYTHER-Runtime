cmake_minimum_required(VERSION 3.25)

if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    project(AytherAudioQaFixture LANGUAGES CXX)
    enable_testing()
endif()

if(AYTHER_CLANG_TIDY_COMMAND)
    set(CMAKE_CXX_CLANG_TIDY "${AYTHER_CLANG_TIDY_COMMAND}")
endif()

add_executable(minos_campaign_audit_test campaign_audit_test.cpp)
target_link_libraries(minos_campaign_audit_test PRIVATE
    minos_cli minos_evidence minos_model_toml)
target_compile_features(minos_campaign_audit_test PRIVATE cxx_std_20)
set_target_properties(minos_campaign_audit_test PROPERTIES CXX_EXTENSIONS OFF)
if(MSVC)
    target_compile_options(minos_campaign_audit_test PRIVATE /W4 /WX /permissive- /EHsc)
else()
    target_compile_options(minos_campaign_audit_test PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME minos_campaign_audit COMMAND minos_campaign_audit_test)
set_tests_properties(minos_campaign_audit PROPERTIES
    LABELS "minos;campaign;evidence;integration" TIMEOUT 15)

if(AYTHER_REQUIRE_AUDIO_QA_ENGINE_PACKAGE)
    get_target_property(qa_engine_include_directories
        Ayther::engine INTERFACE_INCLUDE_DIRECTORIES)
    if(NOT qa_engine_include_directories)
        message(FATAL_ERROR
            "Ayther::engine does not export public include directories")
    endif()
    foreach(include_directory IN LISTS qa_engine_include_directories)
        file(TO_CMAKE_PATH "${include_directory}" normalized_include_directory)
        if(normalized_include_directory MATCHES "/AYTHER-Engine/(src|include)$")
            message(FATAL_ERROR
                "Audio QA must consume an installed Engine package, not "
                "the Engine source tree: ${include_directory}")
        endif()
    endforeach()

    add_executable(minos_engine_package_contract
        engine_package_contract_test.cpp)
    target_link_libraries(minos_engine_package_contract PRIVATE Ayther::engine)
    target_compile_features(minos_engine_package_contract PRIVATE cxx_std_20)
    set_target_properties(minos_engine_package_contract PROPERTIES
        CXX_EXTENSIONS OFF
        RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)
    add_test(NAME minos_engine_package_contract
        COMMAND minos_engine_package_contract)
    set_tests_properties(minos_engine_package_contract PROPERTIES
        LABELS "minos;contract" TIMEOUT 10)

    add_executable(minos_observation_bridge_test
        observation_bridge_test.cpp)
    target_link_libraries(minos_observation_bridge_test PRIVATE
        minos_observation_bridge)
    target_compile_features(minos_observation_bridge_test PRIVATE cxx_std_20)
    set_target_properties(minos_observation_bridge_test PROPERTIES
        CXX_EXTENSIONS OFF)
    if(AYTHER_CLANG_TIDY_COMMAND)
        set_target_properties(minos_observation_bridge_test PROPERTIES
            CXX_CLANG_TIDY "${AYTHER_CLANG_TIDY_COMMAND}")
    endif()
    if(MSVC)
        target_compile_options(minos_observation_bridge_test PRIVATE
            /W4 /WX /permissive- /EHsc)
    else()
        target_compile_options(minos_observation_bridge_test PRIVATE
            -Wall -Wextra -Wpedantic -Werror)
    endif()
    add_test(NAME minos_observation_bridge
        COMMAND minos_observation_bridge_test)
    set_tests_properties(minos_observation_bridge PROPERTIES
        LABELS "minos;contract;integration" TIMEOUT 10)

    add_executable(minos_fact_throughput_test
        fact_throughput_test.cpp)
    target_link_libraries(minos_fact_throughput_test PRIVATE
        minos_observation_bridge minos_model_toml)
    target_compile_features(minos_fact_throughput_test PRIVATE cxx_std_20)
    set_target_properties(minos_fact_throughput_test PROPERTIES
        CXX_EXTENSIONS OFF)
    if(AYTHER_CLANG_TIDY_COMMAND)
        set_target_properties(minos_fact_throughput_test PROPERTIES
            CXX_CLANG_TIDY "${AYTHER_CLANG_TIDY_COMMAND}")
    endif()
    if(MSVC)
        target_compile_options(minos_fact_throughput_test PRIVATE
            /W4 /WX /permissive- /EHsc)
    else()
        target_compile_options(minos_fact_throughput_test PRIVATE
            -Wall -Wextra -Wpedantic -Werror)
    endif()
    add_test(NAME minos_fact_throughput
        COMMAND minos_fact_throughput_test)
    set_tests_properties(minos_fact_throughput PROPERTIES
        LABELS "minos;integration;limits" TIMEOUT 70)

    add_executable(minos_fact_burst_limits_test
        fact_burst_limits_test.cpp)
    target_link_libraries(minos_fact_burst_limits_test PRIVATE
        minos_observation_bridge minos_model_toml)
    target_compile_features(minos_fact_burst_limits_test PRIVATE cxx_std_20)
    set_target_properties(minos_fact_burst_limits_test PROPERTIES
        CXX_EXTENSIONS OFF)
    if(AYTHER_CLANG_TIDY_COMMAND)
        set_target_properties(minos_fact_burst_limits_test PROPERTIES
            CXX_CLANG_TIDY "${AYTHER_CLANG_TIDY_COMMAND}")
    endif()
    if(MSVC)
        target_compile_options(minos_fact_burst_limits_test PRIVATE
            /W4 /WX /permissive- /EHsc)
    else()
        target_compile_options(minos_fact_burst_limits_test PRIVATE
            -Wall -Wextra -Wpedantic -Werror)
    endif()
    add_test(NAME minos_fact_burst_limits
        COMMAND minos_fact_burst_limits_test)
    set_tests_properties(minos_fact_burst_limits PROPERTIES
        LABELS "minos;integration;limits" TIMEOUT 10)

    add_executable(minos_private_frame_instrumentation_cost
        private_frame_instrumentation_cost.cpp)
    target_link_libraries(minos_private_frame_instrumentation_cost PRIVATE
        minos_engine_replay minos_observation_bridge)
    target_compile_features(minos_private_frame_instrumentation_cost PRIVATE
        cxx_std_20)
    set_target_properties(minos_private_frame_instrumentation_cost PROPERTIES
        CXX_EXTENSIONS OFF)
    if(AYTHER_CLANG_TIDY_COMMAND)
        set_target_properties(minos_private_frame_instrumentation_cost PROPERTIES
            CXX_CLANG_TIDY "${AYTHER_CLANG_TIDY_COMMAND}")
    endif()
    if(MSVC)
        target_compile_options(minos_private_frame_instrumentation_cost PRIVATE
            /W4 /WX /permissive- /EHsc)
    else()
        target_compile_options(minos_private_frame_instrumentation_cost PRIVATE
            -Wall -Wextra -Wpedantic -Werror)
    endif()

    if(WIN32)
        add_executable(minos_memory_budget_test memory_budget_test.cpp)
        target_link_libraries(minos_memory_budget_test PRIVATE
            minos_observation_bridge Psapi)
        target_compile_features(minos_memory_budget_test PRIVATE cxx_std_20)
        set_target_properties(minos_memory_budget_test PROPERTIES
            CXX_EXTENSIONS OFF)
        if(AYTHER_CLANG_TIDY_COMMAND)
            set_target_properties(minos_memory_budget_test PROPERTIES
                CXX_CLANG_TIDY "${AYTHER_CLANG_TIDY_COMMAND}")
        endif()
        if(MSVC)
            target_compile_options(minos_memory_budget_test PRIVATE
                /W4 /WX /permissive- /EHsc)
        else()
            target_compile_options(minos_memory_budget_test PRIVATE
                -Wall -Wextra -Wpedantic -Werror)
        endif()
        add_test(NAME minos_memory_budget
            COMMAND minos_memory_budget_test)
        set_tests_properties(minos_memory_budget PROPERTIES
            LABELS "minos;integration;limits;performance" TIMEOUT 20)
    endif()

    add_executable(minos_engine_game_state_restore_test
        engine_game_state_restore_test.cpp)
    target_link_libraries(minos_engine_game_state_restore_test PRIVATE
        minos_engine_replay)
    target_compile_features(minos_engine_game_state_restore_test PRIVATE
        cxx_std_20)
    set_target_properties(minos_engine_game_state_restore_test PROPERTIES
        CXX_EXTENSIONS OFF)
    if(AYTHER_CLANG_TIDY_COMMAND)
        set_target_properties(minos_engine_game_state_restore_test PROPERTIES
            CXX_CLANG_TIDY "${AYTHER_CLANG_TIDY_COMMAND}")
    endif()
    if(MSVC)
        target_compile_options(minos_engine_game_state_restore_test PRIVATE
            /W4 /WX /permissive- /EHsc)
    else()
        target_compile_options(minos_engine_game_state_restore_test PRIVATE
            -Wall -Wextra -Wpedantic -Werror)
    endif()
    add_test(NAME minos_engine_game_state_restore
        COMMAND minos_engine_game_state_restore_test)
    set_tests_properties(minos_engine_game_state_restore PROPERTIES
        LABELS "minos;contract;integration" TIMEOUT 10)

    add_executable(minos_engine_hd_initialization_test
        engine_hd_initialization_test.cpp)
    target_link_libraries(minos_engine_hd_initialization_test PRIVATE
        minos_engine_replay)
    target_compile_features(minos_engine_hd_initialization_test PRIVATE
        cxx_std_20)
    set_target_properties(minos_engine_hd_initialization_test PROPERTIES
        CXX_EXTENSIONS OFF)
    if(AYTHER_CLANG_TIDY_COMMAND)
        set_target_properties(minos_engine_hd_initialization_test PROPERTIES
            CXX_CLANG_TIDY "${AYTHER_CLANG_TIDY_COMMAND}")
    endif()
    if(MSVC)
        target_compile_options(minos_engine_hd_initialization_test PRIVATE
            /W4 /WX /permissive- /EHsc)
    else()
        target_compile_options(minos_engine_hd_initialization_test PRIVATE
            -Wall -Wextra -Wpedantic -Werror)
    endif()
    add_test(NAME minos_engine_hd_initialization
        COMMAND minos_engine_hd_initialization_test)
    set_tests_properties(minos_engine_hd_initialization PROPERTIES
        LABELS "minos;contract;integration" TIMEOUT 10)

    add_executable(minos_engine_recording_replay_test
        engine_recording_replay_test.cpp)
    target_link_libraries(minos_engine_recording_replay_test PRIVATE
        minos_engine_replay)
    target_compile_features(minos_engine_recording_replay_test PRIVATE
        cxx_std_20)
    set_target_properties(minos_engine_recording_replay_test PROPERTIES
        CXX_EXTENSIONS OFF)
    if(AYTHER_CLANG_TIDY_COMMAND)
        set_target_properties(minos_engine_recording_replay_test PROPERTIES
            CXX_CLANG_TIDY "${AYTHER_CLANG_TIDY_COMMAND}")
    endif()
    if(MSVC)
        target_compile_options(minos_engine_recording_replay_test PRIVATE
            /W4 /WX /permissive- /EHsc)
    else()
        target_compile_options(minos_engine_recording_replay_test PRIVATE
            -Wall -Wextra -Wpedantic -Werror)
    endif()
    add_test(NAME minos_engine_recording_replay
        COMMAND minos_engine_recording_replay_test)
    set_tests_properties(minos_engine_recording_replay PROPERTIES
        LABELS "minos;contract;integration" TIMEOUT 10)

    add_executable(minos_engine_replay_production_close_test
        engine_replay_production_close_test.cpp)
    target_link_libraries(minos_engine_replay_production_close_test PRIVATE
        minos_engine_replay)
    target_compile_features(minos_engine_replay_production_close_test PRIVATE
        cxx_std_20)
    set_target_properties(minos_engine_replay_production_close_test PROPERTIES
        CXX_EXTENSIONS OFF)
    if(AYTHER_CLANG_TIDY_COMMAND)
        set_target_properties(minos_engine_replay_production_close_test PROPERTIES
            CXX_CLANG_TIDY "${AYTHER_CLANG_TIDY_COMMAND}")
    endif()
    if(MSVC)
        target_compile_options(minos_engine_replay_production_close_test PRIVATE
            /W4 /WX /permissive- /EHsc)
    else()
        target_compile_options(minos_engine_replay_production_close_test PRIVATE
            -Wall -Wextra -Wpedantic -Werror)
    endif()
    add_test(NAME minos_engine_replay_production_close
        COMMAND minos_engine_replay_production_close_test)
    set_tests_properties(minos_engine_replay_production_close PROPERTIES
        LABELS "minos;contract;integration" TIMEOUT 10)
endif()

add_subdirectory("${CMAKE_CURRENT_SOURCE_DIR}/../../tools/minos"
    "${CMAKE_CURRENT_BINARY_DIR}/domain")
add_test(NAME minos_check_entry
    COMMAND ${CMAKE_COMMAND}
        "-DCHECK_EXE=$<TARGET_FILE:minos>"
        "-DTEST_ROOT=${CMAKE_CURRENT_BINARY_DIR}/check-entry/$<CONFIG>"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/check_entry_test.cmake")
set_tests_properties(minos_check_entry PROPERTIES
    LABELS "minos;cli;integration" TIMEOUT 10)
add_executable(minos_check_options_test check_options_test.cpp)
target_link_libraries(minos_check_options_test PRIVATE minos_cli)
target_compile_features(minos_check_options_test PRIVATE cxx_std_20)
set_target_properties(minos_check_options_test PROPERTIES CXX_EXTENSIONS OFF)
if(AYTHER_CLANG_TIDY_COMMAND)
    set_target_properties(minos_check_options_test PROPERTIES
        CXX_CLANG_TIDY "${AYTHER_CLANG_TIDY_COMMAND}")
endif()
if(MSVC)
    target_compile_options(minos_check_options_test PRIVATE
        /W4 /WX /permissive- /EHsc)
else()
    target_compile_options(minos_check_options_test PRIVATE
        -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME minos_check_options COMMAND minos_check_options_test)
set_tests_properties(minos_check_options PROPERTIES
    LABELS "minos;cli;unit" TIMEOUT 10)

# Spec 006 (RF-2): the pad timeline grammar, compilation and input source.
add_executable(minos_pad_timeline_test pad_timeline_test.cpp)
target_link_libraries(minos_pad_timeline_test PRIVATE minos_domain)
target_compile_features(minos_pad_timeline_test PRIVATE cxx_std_20)
set_target_properties(minos_pad_timeline_test PROPERTIES CXX_EXTENSIONS OFF)
if(AYTHER_CLANG_TIDY_COMMAND)
    set_target_properties(minos_pad_timeline_test PROPERTIES
        CXX_CLANG_TIDY "${AYTHER_CLANG_TIDY_COMMAND}")
endif()
if(MSVC)
    target_compile_options(minos_pad_timeline_test PRIVATE
        /W4 /WX /permissive- /EHsc)
else()
    target_compile_options(minos_pad_timeline_test PRIVATE
        -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME minos_pad_timeline COMMAND minos_pad_timeline_test)
set_tests_properties(minos_pad_timeline PROPERTIES
    LABELS "minos;unit" TIMEOUT 10)
add_executable(minos_check_option_descriptors_test check_option_descriptors_test.cpp)
target_link_libraries(minos_check_option_descriptors_test PRIVATE
    minos_cli tomlplusplus::tomlplusplus)
target_compile_features(minos_check_option_descriptors_test PRIVATE cxx_std_20)
set_target_properties(minos_check_option_descriptors_test PROPERTIES CXX_EXTENSIONS OFF)
if(AYTHER_CLANG_TIDY_COMMAND)
    set_target_properties(minos_check_option_descriptors_test PROPERTIES
        CXX_CLANG_TIDY "${AYTHER_CLANG_TIDY_COMMAND}")
endif()
if(MSVC)
    target_compile_options(minos_check_option_descriptors_test PRIVATE
        /W4 /WX /permissive- /EHsc)
else()
    target_compile_options(minos_check_option_descriptors_test PRIVATE
        -Wall -Wextra -Wpedantic -Werror)
endif()
if(WIN32)
    find_file(qa_descriptor_toml_dll_release NAMES tomlplusplus-3.dll
        PATHS "${tomlplusplus_DIR}/../../bin" NO_DEFAULT_PATH REQUIRED)
    find_file(qa_descriptor_toml_dll_debug NAMES tomlplusplus-3.dll
        PATHS "${tomlplusplus_DIR}/../../debug/bin" NO_DEFAULT_PATH REQUIRED)
    add_custom_command(TARGET minos_check_option_descriptors_test POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "$<IF:$<CONFIG:Debug>,${qa_descriptor_toml_dll_debug},${qa_descriptor_toml_dll_release}>"
            "$<TARGET_FILE_DIR:minos_check_option_descriptors_test>" VERBATIM)
endif()
add_test(NAME minos_check_option_descriptors
    COMMAND minos_check_option_descriptors_test
        "${CMAKE_CURRENT_SOURCE_DIR}/fixtures/rf1-option-inventory-beta8.toml"
        "$<TARGET_FILE:minos>" "${PROJECT_SOURCE_DIR}")
set_tests_properties(minos_check_option_descriptors PROPERTIES
    LABELS "minos;cli;unit;contract" TIMEOUT 10)
add_executable(minos_take_plan_test take_plan_test.cpp)
target_link_libraries(minos_take_plan_test PRIVATE minos_cli)
target_compile_features(minos_take_plan_test PRIVATE cxx_std_20)
set_target_properties(minos_take_plan_test PROPERTIES CXX_EXTENSIONS OFF)
if(AYTHER_CLANG_TIDY_COMMAND)
    set_target_properties(minos_take_plan_test PROPERTIES
        CXX_CLANG_TIDY "${AYTHER_CLANG_TIDY_COMMAND}")
endif()
if(MSVC)
    target_compile_options(minos_take_plan_test PRIVATE
        /W4 /WX /permissive- /EHsc)
else()
    target_compile_options(minos_take_plan_test PRIVATE
        -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME minos_take_plan COMMAND minos_take_plan_test)
set_tests_properties(minos_take_plan PROPERTIES
    LABELS "minos;cli;unit" TIMEOUT 10)
add_executable(minos_material_preflight_test material_preflight_test.cpp)
target_link_libraries(minos_material_preflight_test PRIVATE minos_cli)
target_compile_features(minos_material_preflight_test PRIVATE cxx_std_20)
set_target_properties(minos_material_preflight_test PROPERTIES CXX_EXTENSIONS OFF)
if(AYTHER_CLANG_TIDY_COMMAND)
    set_target_properties(minos_material_preflight_test PROPERTIES
        CXX_CLANG_TIDY "${AYTHER_CLANG_TIDY_COMMAND}")
endif()
if(MSVC)
    target_compile_options(minos_material_preflight_test PRIVATE
        /W4 /WX /permissive- /EHsc)
else()
    target_compile_options(minos_material_preflight_test PRIVATE
        -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME minos_material_preflight COMMAND minos_material_preflight_test)
set_tests_properties(minos_material_preflight PROPERTIES
    LABELS "minos;cli;unit" TIMEOUT 30)
add_executable(minos_take_preflight_test take_preflight_test.cpp)
target_link_libraries(minos_take_preflight_test PRIVATE minos_cli)
target_compile_features(minos_take_preflight_test PRIVATE cxx_std_20)
set_target_properties(minos_take_preflight_test PROPERTIES CXX_EXTENSIONS OFF)
if(AYTHER_CLANG_TIDY_COMMAND)
    set_target_properties(minos_take_preflight_test PROPERTIES
        CXX_CLANG_TIDY "${AYTHER_CLANG_TIDY_COMMAND}")
endif()
if(MSVC)
    target_compile_options(minos_take_preflight_test PRIVATE
        /W4 /WX /permissive- /EHsc)
else()
    target_compile_options(minos_take_preflight_test PRIVATE
        -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME minos_take_preflight COMMAND minos_take_preflight_test)
set_tests_properties(minos_take_preflight PROPERTIES
    LABELS "minos;cli;unit" TIMEOUT 30)
add_executable(minos_state_inspection_test state_inspection_test.cpp)
target_link_libraries(minos_state_inspection_test PRIVATE minos_domain)
target_compile_features(minos_state_inspection_test PRIVATE cxx_std_20)
set_target_properties(minos_state_inspection_test PROPERTIES CXX_EXTENSIONS OFF)
if(AYTHER_CLANG_TIDY_COMMAND)
    set_target_properties(minos_state_inspection_test PROPERTIES
        CXX_CLANG_TIDY "${AYTHER_CLANG_TIDY_COMMAND}")
endif()
if(MSVC)
    target_compile_options(minos_state_inspection_test PRIVATE
        /W4 /WX /permissive- /EHsc)
else()
    target_compile_options(minos_state_inspection_test PRIVATE
        -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME minos_state_inspection COMMAND minos_state_inspection_test)
set_tests_properties(minos_state_inspection PROPERTIES
    LABELS "minos;domain;unit" TIMEOUT 30)
add_executable(minos_grammar_state_fuzz_test grammar_state_fuzz_test.cpp)
target_link_libraries(minos_grammar_state_fuzz_test PRIVATE minos_domain)
target_compile_features(minos_grammar_state_fuzz_test PRIVATE cxx_std_20)
set_target_properties(minos_grammar_state_fuzz_test PROPERTIES CXX_EXTENSIONS OFF)
if(AYTHER_CLANG_TIDY_COMMAND)
    set_target_properties(minos_grammar_state_fuzz_test PROPERTIES
        CXX_CLANG_TIDY "${AYTHER_CLANG_TIDY_COMMAND}")
endif()
if(MSVC)
    target_compile_options(minos_grammar_state_fuzz_test PRIVATE
        /W4 /WX /permissive- /EHsc)
else()
    target_compile_options(minos_grammar_state_fuzz_test PRIVATE
        -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME minos_grammar_state_fuzz COMMAND minos_grammar_state_fuzz_test)
set_tests_properties(minos_grammar_state_fuzz PROPERTIES
    LABELS "minos;domain;unit" TIMEOUT 30)
add_executable(minos_frame_digest_test frame_digest_test.cpp)
target_link_libraries(minos_frame_digest_test PRIVATE minos_domain)
target_compile_features(minos_frame_digest_test PRIVATE cxx_std_20)
set_target_properties(minos_frame_digest_test PROPERTIES CXX_EXTENSIONS OFF)
if(AYTHER_CLANG_TIDY_COMMAND)
    set_target_properties(minos_frame_digest_test PROPERTIES
        CXX_CLANG_TIDY "${AYTHER_CLANG_TIDY_COMMAND}")
endif()
if(MSVC)
    target_compile_options(minos_frame_digest_test PRIVATE
        /W4 /WX /permissive- /EHsc)
else()
    target_compile_options(minos_frame_digest_test PRIVATE
        -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME minos_frame_digest COMMAND minos_frame_digest_test)
set_tests_properties(minos_frame_digest PROPERTIES
    LABELS "minos;domain;unit" TIMEOUT 30)
add_executable(minos_compare_analysis_test compare_analysis_test.cpp)
target_link_libraries(minos_compare_analysis_test PRIVATE minos_evidence)
target_compile_features(minos_compare_analysis_test PRIVATE cxx_std_20)
set_target_properties(minos_compare_analysis_test PROPERTIES CXX_EXTENSIONS OFF)
if(AYTHER_CLANG_TIDY_COMMAND)
    set_target_properties(minos_compare_analysis_test PROPERTIES
        CXX_CLANG_TIDY "${AYTHER_CLANG_TIDY_COMMAND}")
endif()
if(MSVC)
    target_compile_options(minos_compare_analysis_test PRIVATE
        /W4 /WX /permissive- /EHsc)
else()
    target_compile_options(minos_compare_analysis_test PRIVATE
        -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME minos_compare_analysis COMMAND minos_compare_analysis_test)
set_tests_properties(minos_compare_analysis PROPERTIES
    LABELS "minos;evidence;unit" TIMEOUT 30)
add_executable(minos_request_summary_store_test request_summary_store_test.cpp)
target_link_libraries(minos_request_summary_store_test PRIVATE minos_cli)
target_compile_features(minos_request_summary_store_test PRIVATE cxx_std_20)
set_target_properties(minos_request_summary_store_test PROPERTIES CXX_EXTENSIONS OFF)
if(MSVC)
    target_compile_options(minos_request_summary_store_test PRIVATE
        /W4 /WX /permissive- /EHsc)
else()
    target_compile_options(minos_request_summary_store_test PRIVATE
        -Wall -Wextra -Wpedantic -Werror)
endif()
if(WIN32)
    add_custom_command(TARGET minos_request_summary_store_test POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "$<IF:$<CONFIG:Debug>,${qa_descriptor_toml_dll_debug},${qa_descriptor_toml_dll_release}>"
            "$<TARGET_FILE_DIR:minos_request_summary_store_test>" VERBATIM)
endif()
add_test(NAME minos_request_summary_store COMMAND minos_request_summary_store_test)
set_tests_properties(minos_request_summary_store PROPERTIES
    LABELS "minos;cli;unit" TIMEOUT 10)
add_executable(minos_runtime_protocol_v11_test runtime_protocol_v11_test.cpp)
target_link_libraries(minos_runtime_protocol_v11_test PRIVATE minos_cli
    minos_model_toml)
target_compile_features(minos_runtime_protocol_v11_test PRIVATE cxx_std_20)
set_target_properties(minos_runtime_protocol_v11_test PROPERTIES CXX_EXTENSIONS OFF)
if(MSVC)
    target_compile_options(minos_runtime_protocol_v11_test PRIVATE
        /W4 /WX /permissive- /EHsc)
else()
    target_compile_options(minos_runtime_protocol_v11_test PRIVATE
        -Wall -Wextra -Wpedantic -Werror)
endif()
if(WIN32)
    add_custom_command(TARGET minos_runtime_protocol_v11_test POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "$<IF:$<CONFIG:Debug>,${qa_descriptor_toml_dll_debug},${qa_descriptor_toml_dll_release}>"
            "$<TARGET_FILE_DIR:minos_runtime_protocol_v11_test>" VERBATIM)
endif()
add_test(NAME minos_runtime_protocol_v11 COMMAND minos_runtime_protocol_v11_test)
set_tests_properties(minos_runtime_protocol_v11 PROPERTIES
    LABELS "minos;protocol;unit" TIMEOUT 10)
add_executable(minos_inspection_evidence_test inspection_evidence_test.cpp)
target_link_libraries(minos_inspection_evidence_test PRIVATE minos_cli)
target_compile_features(minos_inspection_evidence_test PRIVATE cxx_std_20)
set_target_properties(minos_inspection_evidence_test PROPERTIES CXX_EXTENSIONS OFF)
if(MSVC)
    target_compile_options(minos_inspection_evidence_test PRIVATE
        /W4 /WX /permissive- /EHsc)
else()
    target_compile_options(minos_inspection_evidence_test PRIVATE
        -Wall -Wextra -Wpedantic -Werror)
endif()
if(WIN32)
    add_custom_command(TARGET minos_inspection_evidence_test POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "$<IF:$<CONFIG:Debug>,${qa_descriptor_toml_dll_debug},${qa_descriptor_toml_dll_release}>"
            "$<TARGET_FILE_DIR:minos_inspection_evidence_test>" VERBATIM)
endif()
add_test(NAME minos_inspection_evidence COMMAND minos_inspection_evidence_test)
set_tests_properties(minos_inspection_evidence PROPERTIES
    LABELS "minos;evidence;unit" TIMEOUT 10)
# Spec 002 (DI-25): isolated late frames are tolerated within a bound.
add_executable(minos_presentation_tolerance_test presentation_tolerance_test.cpp)
target_link_libraries(minos_presentation_tolerance_test PRIVATE minos_cli)
target_compile_features(minos_presentation_tolerance_test PRIVATE cxx_std_20)
set_target_properties(minos_presentation_tolerance_test PROPERTIES CXX_EXTENSIONS OFF)
if(MSVC)
    target_compile_options(minos_presentation_tolerance_test PRIVATE /W4 /WX /permissive- /EHsc)
else()
    target_compile_options(minos_presentation_tolerance_test PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()
if(WIN32)
    add_custom_command(TARGET minos_presentation_tolerance_test POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "$<IF:$<CONFIG:Debug>,${qa_descriptor_toml_dll_debug},${qa_descriptor_toml_dll_release}>"
            "$<TARGET_FILE_DIR:minos_presentation_tolerance_test>" VERBATIM)
endif()
add_test(NAME minos_presentation_tolerance COMMAND minos_presentation_tolerance_test)
set_tests_properties(minos_presentation_tolerance PROPERTIES LABELS "minos;unit" TIMEOUT 10)
# Spec 002 (D-6b): the supervisor reads the Runtime's channel ahead of durable persistence.
add_executable(minos_channel_pump_test channel_pump_test.cpp)
target_link_libraries(minos_channel_pump_test PRIVATE minos_transport)
target_compile_features(minos_channel_pump_test PRIVATE cxx_std_20)
set_target_properties(minos_channel_pump_test PROPERTIES CXX_EXTENSIONS OFF)
if(MSVC)
    target_compile_options(minos_channel_pump_test PRIVATE /W4 /WX /permissive- /EHsc)
else()
    target_compile_options(minos_channel_pump_test PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME minos_channel_pump COMMAND minos_channel_pump_test)
set_tests_properties(minos_channel_pump PROPERTIES LABELS "minos;transport;unit" TIMEOUT 20)
add_executable(minos_inspection_visit_limit_test inspection_visit_limit_test.cpp)
target_link_libraries(minos_inspection_visit_limit_test PRIVATE minos_cli)
target_compile_features(minos_inspection_visit_limit_test PRIVATE cxx_std_20)
set_target_properties(minos_inspection_visit_limit_test PROPERTIES CXX_EXTENSIONS OFF)
if(MSVC)
    target_compile_options(minos_inspection_visit_limit_test PRIVATE
        /W4 /WX /permissive- /EHsc)
else()
    target_compile_options(minos_inspection_visit_limit_test PRIVATE
        -Wall -Wextra -Wpedantic -Werror)
endif()
if(WIN32)
    add_custom_command(TARGET minos_inspection_visit_limit_test POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "$<IF:$<CONFIG:Debug>,${qa_descriptor_toml_dll_debug},${qa_descriptor_toml_dll_release}>"
            "$<TARGET_FILE_DIR:minos_inspection_visit_limit_test>" VERBATIM)
endif()
add_test(NAME minos_inspection_visit_limit COMMAND minos_inspection_visit_limit_test)
set_tests_properties(minos_inspection_visit_limit PROPERTIES
    LABELS "minos;evidence;limits;unit" TIMEOUT 10)
add_executable(minos_inspection_facts_test inspection_facts_test.cpp)
target_link_libraries(minos_inspection_facts_test PRIVATE minos_cli
    minos_evidence minos_model_toml minos_transport)
target_compile_features(minos_inspection_facts_test PRIVATE cxx_std_20)
set_target_properties(minos_inspection_facts_test PROPERTIES CXX_EXTENSIONS OFF)
if(MSVC)
    target_compile_options(minos_inspection_facts_test PRIVATE
        /W4 /WX /permissive- /EHsc)
else()
    target_compile_options(minos_inspection_facts_test PRIVATE
        -Wall -Wextra -Wpedantic -Werror)
endif()
if(WIN32)
    add_custom_command(TARGET minos_inspection_facts_test POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "$<IF:$<CONFIG:Debug>,${qa_descriptor_toml_dll_debug},${qa_descriptor_toml_dll_release}>"
            "$<TARGET_FILE_DIR:minos_inspection_facts_test>" VERBATIM)
endif()
add_test(NAME minos_inspection_facts COMMAND minos_inspection_facts_test)
set_tests_properties(minos_inspection_facts PROPERTIES
    LABELS "minos;evidence;unit" TIMEOUT 10)
add_executable(minos_evidence_completeness_test evidence_completeness_test.cpp)
target_link_libraries(minos_evidence_completeness_test PRIVATE minos_cli)
target_compile_features(minos_evidence_completeness_test PRIVATE cxx_std_20)
set_target_properties(minos_evidence_completeness_test PROPERTIES CXX_EXTENSIONS OFF)
if(MSVC)
    target_compile_options(minos_evidence_completeness_test PRIVATE
        /W4 /WX /permissive- /EHsc)
else()
    target_compile_options(minos_evidence_completeness_test PRIVATE
        -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME minos_evidence_completeness COMMAND minos_evidence_completeness_test)
set_tests_properties(minos_evidence_completeness PROPERTIES
    LABELS "minos;evidence;unit" TIMEOUT 10)
add_executable(minos_evidence_schema_v11_test evidence_schema_v11_test.cpp)
target_link_libraries(minos_evidence_schema_v11_test PRIVATE minos_cli
    minos_model_toml tomlplusplus::tomlplusplus)
target_compile_features(minos_evidence_schema_v11_test PRIVATE cxx_std_20)
set_target_properties(minos_evidence_schema_v11_test PROPERTIES CXX_EXTENSIONS OFF)
if(MSVC)
    target_compile_options(minos_evidence_schema_v11_test PRIVATE
        /W4 /WX /permissive- /EHsc)
else()
    target_compile_options(minos_evidence_schema_v11_test PRIVATE
        -Wall -Wextra -Wpedantic -Werror)
endif()
if(WIN32)
    add_custom_command(TARGET minos_evidence_schema_v11_test POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "$<IF:$<CONFIG:Debug>,${qa_descriptor_toml_dll_debug},${qa_descriptor_toml_dll_release}>"
            "$<TARGET_FILE_DIR:minos_evidence_schema_v11_test>" VERBATIM)
endif()
add_test(NAME minos_evidence_schema_v11 COMMAND minos_evidence_schema_v11_test)
set_tests_properties(minos_evidence_schema_v11 PROPERTIES
    LABELS "minos;evidence;unit" TIMEOUT 10)
add_executable(minos_request_terminal_arbiter_test request_terminal_arbiter_test.cpp)
target_link_libraries(minos_request_terminal_arbiter_test PRIVATE minos_cli)
target_compile_features(minos_request_terminal_arbiter_test PRIVATE cxx_std_20)
set_target_properties(minos_request_terminal_arbiter_test PROPERTIES CXX_EXTENSIONS OFF)
if(AYTHER_CLANG_TIDY_COMMAND)
    set_target_properties(minos_request_terminal_arbiter_test PROPERTIES
        CXX_CLANG_TIDY "${AYTHER_CLANG_TIDY_COMMAND}")
endif()
if(MSVC)
    target_compile_options(minos_request_terminal_arbiter_test PRIVATE
        /W4 /WX /permissive- /EHsc)
else()
    target_compile_options(minos_request_terminal_arbiter_test PRIVATE
        -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME minos_request_terminal_arbiter COMMAND minos_request_terminal_arbiter_test)
set_tests_properties(minos_request_terminal_arbiter PROPERTIES
    LABELS "minos;cli;unit" TIMEOUT 10)
add_executable(minos_runtime_probe_test runtime_probe_test.cpp)
target_link_libraries(minos_runtime_probe_test PRIVATE minos_cli)
target_compile_features(minos_runtime_probe_test PRIVATE cxx_std_20)
set_target_properties(minos_runtime_probe_test PROPERTIES CXX_EXTENSIONS OFF)
if(AYTHER_CLANG_TIDY_COMMAND)
    set_target_properties(minos_runtime_probe_test PROPERTIES
        CXX_CLANG_TIDY "${AYTHER_CLANG_TIDY_COMMAND}")
endif()
if(MSVC)
    target_compile_options(minos_runtime_probe_test PRIVATE
        /W4 /WX /permissive- /EHsc)
else()
    target_compile_options(minos_runtime_probe_test PRIVATE
        -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME minos_runtime_probe COMMAND minos_runtime_probe_test)
set_tests_properties(minos_runtime_probe PROPERTIES
    LABELS "minos;cli;unit" TIMEOUT 10)
add_executable(minos_json_fields_test json_fields_test.cpp)
target_link_libraries(minos_json_fields_test PRIVATE minos_cli)
target_compile_features(minos_json_fields_test PRIVATE cxx_std_20)
set_target_properties(minos_json_fields_test PROPERTIES CXX_EXTENSIONS OFF)
if(AYTHER_CLANG_TIDY_COMMAND)
    set_target_properties(minos_json_fields_test PROPERTIES
        CXX_CLANG_TIDY "${AYTHER_CLANG_TIDY_COMMAND}")
endif()
if(MSVC)
    target_compile_options(minos_json_fields_test PRIVATE
        /W4 /WX /permissive- /EHsc)
else()
    target_compile_options(minos_json_fields_test PRIVATE
        -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME minos_json_fields COMMAND minos_json_fields_test)
set_tests_properties(minos_json_fields PROPERTIES
    LABELS "minos;cli;unit" TIMEOUT 10)
add_executable(minos_effective_values_test effective_values_test.cpp)
target_link_libraries(minos_effective_values_test PRIVATE minos_cli)
target_compile_features(minos_effective_values_test PRIVATE cxx_std_20)
set_target_properties(minos_effective_values_test PROPERTIES CXX_EXTENSIONS OFF)
if(AYTHER_CLANG_TIDY_COMMAND)
    set_target_properties(minos_effective_values_test PROPERTIES
        CXX_CLANG_TIDY "${AYTHER_CLANG_TIDY_COMMAND}")
endif()
if(MSVC)
    target_compile_options(minos_effective_values_test PRIVATE
        /W4 /WX /permissive- /EHsc)
else()
    target_compile_options(minos_effective_values_test PRIVATE
        -Wall -Wextra -Wpedantic -Werror)
endif()
if(WIN32)
    add_custom_command(TARGET minos_effective_values_test POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "$<IF:$<CONFIG:Debug>,${qa_descriptor_toml_dll_debug},${qa_descriptor_toml_dll_release}>"
            "$<TARGET_FILE_DIR:minos_effective_values_test>" VERBATIM)
endif()
add_test(NAME minos_effective_values COMMAND minos_effective_values_test)
set_tests_properties(minos_effective_values PROPERTIES
    LABELS "minos;cli;unit" TIMEOUT 10)
add_executable(minos_check_admission_test check_admission_test.cpp)
target_link_libraries(minos_check_admission_test PRIVATE minos_cli)
target_compile_features(minos_check_admission_test PRIVATE cxx_std_20)
set_target_properties(minos_check_admission_test PROPERTIES CXX_EXTENSIONS OFF)
if(AYTHER_CLANG_TIDY_COMMAND)
    set_target_properties(minos_check_admission_test PROPERTIES
        CXX_CLANG_TIDY "${AYTHER_CLANG_TIDY_COMMAND}")
endif()
if(MSVC)
    target_compile_options(minos_check_admission_test PRIVATE
        /W4 /WX /permissive- /EHsc)
else()
    target_compile_options(minos_check_admission_test PRIVATE
        -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME minos_check_admission COMMAND minos_check_admission_test)
set_tests_properties(minos_check_admission PROPERTIES
    LABELS "minos;cli;integration" TIMEOUT 15)
add_executable(minos_check_cancellation_test check_cancellation_test.cpp)
target_link_libraries(minos_check_cancellation_test PRIVATE
    minos_cli)
target_compile_features(minos_check_cancellation_test PRIVATE cxx_std_20)
set_target_properties(minos_check_cancellation_test PROPERTIES
    CXX_EXTENSIONS OFF)
if(AYTHER_CLANG_TIDY_COMMAND)
    set_target_properties(minos_check_cancellation_test PROPERTIES
        CXX_CLANG_TIDY "${AYTHER_CLANG_TIDY_COMMAND}")
endif()
if(MSVC)
    target_compile_options(minos_check_cancellation_test PRIVATE
        /W4 /WX /permissive- /EHsc)
else()
    target_compile_options(minos_check_cancellation_test PRIVATE
        -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME minos_check_cancellation
    COMMAND minos_check_cancellation_test)
set_tests_properties(minos_check_cancellation PROPERTIES
    LABELS "minos;cli;unit" TIMEOUT 10)
add_executable(minos_check_summary_test check_summary_test.cpp)
target_link_libraries(minos_check_summary_test PRIVATE minos_cli)
target_compile_features(minos_check_summary_test PRIVATE cxx_std_20)
set_target_properties(minos_check_summary_test PROPERTIES
    CXX_EXTENSIONS OFF)
if(AYTHER_CLANG_TIDY_COMMAND)
    set_target_properties(minos_check_summary_test PROPERTIES
        CXX_CLANG_TIDY "${AYTHER_CLANG_TIDY_COMMAND}")
endif()
if(MSVC)
    target_compile_options(minos_check_summary_test PRIVATE
        /W4 /WX /permissive- /EHsc)
else()
    target_compile_options(minos_check_summary_test PRIVATE
        -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME minos_check_summary COMMAND minos_check_summary_test)
set_tests_properties(minos_check_summary PROPERTIES
    LABELS "minos;cli;unit" TIMEOUT 10)
add_executable(minos_check_messages_test check_messages_test.cpp)
target_link_libraries(minos_check_messages_test PRIVATE minos_cli)
target_compile_features(minos_check_messages_test PRIVATE cxx_std_20)
set_target_properties(minos_check_messages_test PROPERTIES
    CXX_EXTENSIONS OFF)
if(AYTHER_CLANG_TIDY_COMMAND)
    set_target_properties(minos_check_messages_test PROPERTIES
        CXX_CLANG_TIDY "${AYTHER_CLANG_TIDY_COMMAND}")
endif()
if(MSVC)
    target_compile_options(minos_check_messages_test PRIVATE
        /W4 /WX /permissive- /EHsc)
else()
    target_compile_options(minos_check_messages_test PRIVATE
        -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME minos_check_messages COMMAND minos_check_messages_test)
set_tests_properties(minos_check_messages PROPERTIES
    LABELS "minos;cli;unit" TIMEOUT 10)
add_executable(minos_evidence_query_index_test
    evidence_query_index_test.cpp)
target_link_libraries(minos_evidence_query_index_test PRIVATE
    minos_cli)
target_compile_features(minos_evidence_query_index_test PRIVATE cxx_std_20)
set_target_properties(minos_evidence_query_index_test PROPERTIES
    CXX_EXTENSIONS OFF)
if(AYTHER_CLANG_TIDY_COMMAND)
    set_target_properties(minos_evidence_query_index_test PROPERTIES
        CXX_CLANG_TIDY "${AYTHER_CLANG_TIDY_COMMAND}")
endif()
if(MSVC)
    target_compile_options(minos_evidence_query_index_test PRIVATE
        /W4 /WX /permissive- /EHsc)
else()
    target_compile_options(minos_evidence_query_index_test PRIVATE
        -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME minos_evidence_query_index
    COMMAND minos_evidence_query_index_test)
set_tests_properties(minos_evidence_query_index PROPERTIES
    LABELS "minos;cli;query;unit" TIMEOUT 10)
add_test(NAME minos_query_entry
    COMMAND ${CMAKE_COMMAND}
        "-DCHECK_EXE=$<TARGET_FILE:minos>"
        "-DQUERY_INDEX=${CMAKE_CURRENT_SOURCE_DIR}/event_audio_query_index.toml"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/query_entry_test.cmake")
set_tests_properties(minos_query_entry PROPERTIES
    LABELS "minos;cli;query;integration" TIMEOUT 10)
add_executable(minos_public_recording_fixture
    public_recording_fixture.cpp)
target_include_directories(minos_public_recording_fixture PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/..")
target_link_libraries(minos_public_recording_fixture PRIVATE
    minos_domain synthetic_libretro_core zstd::libzstd)
target_compile_features(minos_public_recording_fixture PRIVATE cxx_std_20)
set_target_properties(minos_public_recording_fixture PROPERTIES
    CXX_EXTENSIONS OFF)
if(WIN32)
    add_custom_command(TARGET minos_public_recording_fixture POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "$<TARGET_FILE:synthetic_libretro_core>"
            "$<TARGET_FILE_DIR:minos_public_recording_fixture>"
        VERBATIM)
endif()
if(AYTHER_CLANG_TIDY_COMMAND)
    set_target_properties(minos_public_recording_fixture PROPERTIES
        CXX_CLANG_TIDY "${AYTHER_CLANG_TIDY_COMMAND}")
endif()
if(MSVC)
    target_compile_options(minos_public_recording_fixture PRIVATE
        /W4 /WX /permissive- /EHsc)
else()
    target_compile_options(minos_public_recording_fixture PRIVATE
        -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME minos_public_recording_fixture
    COMMAND minos_public_recording_fixture
        "${CMAKE_CURRENT_BINARY_DIR}/fixtures/$<CONFIG>/public-synthetic.arp")
set_tests_properties(minos_public_recording_fixture PROPERTIES
    LABELS "minos;fixture;integration" TIMEOUT 15
    FIXTURES_SETUP minos_public_recording)
# Spec 006 (RF-3.2): the raw serialized state of the synthetic core at power-on, the shape
# of a Lab bookmark, for the timelines that start from a state.
add_test(NAME minos_public_recording_fixture_state
    COMMAND minos_public_recording_fixture
        "${CMAKE_CURRENT_BINARY_DIR}/fixtures/$<CONFIG>/public-synthetic.state" --state)
set_tests_properties(minos_public_recording_fixture_state PROPERTIES
    LABELS "minos;fixture" TIMEOUT 15
    PASS_REGULAR_EXPRESSION "public_recording_fixture: state_bytes="
    FIXTURES_SETUP minos_public_recording)
# Spec 002, BR-152 (RF-2.8): synthetic takes of N frames, among them the take of one frame.
foreach(frames IN ITEMS 1 6 600)
    add_test(NAME minos_public_recording_fixture_${frames}
        COMMAND minos_public_recording_fixture
            "${CMAKE_CURRENT_BINARY_DIR}/fixtures/$<CONFIG>/public-synthetic-${frames}.arp"
            --frames ${frames})
    set_tests_properties(minos_public_recording_fixture_${frames} PROPERTIES
        LABELS "minos;fixture" TIMEOUT 30
        PASS_REGULAR_EXPRESSION "public_recording_fixture: frames=${frames} "
        FIXTURES_SETUP minos_public_recording)
endforeach()
add_test(NAME minos_public_recording_fixture_zero
    COMMAND minos_public_recording_fixture
        "${CMAKE_CURRENT_BINARY_DIR}/fixtures/$<CONFIG>/public-synthetic-0.arp" --frames 0)
set_tests_properties(minos_public_recording_fixture_zero PROPERTIES
    LABELS "minos;fixture" TIMEOUT 30 WILL_FAIL TRUE)
add_executable(minos_public_pack_fixture public_pack_fixture.cpp)
target_link_libraries(minos_public_pack_fixture PRIVATE Ayther::engine)
target_compile_features(minos_public_pack_fixture PRIVATE cxx_std_20)
set_target_properties(minos_public_pack_fixture PROPERTIES CXX_EXTENSIONS OFF)
if(AYTHER_CLANG_TIDY_COMMAND)
    set_target_properties(minos_public_pack_fixture PROPERTIES
        CXX_CLANG_TIDY "${AYTHER_CLANG_TIDY_COMMAND}")
endif()
if(MSVC)
    target_compile_options(minos_public_pack_fixture PRIVATE
        /W4 /WX /permissive- /EHsc)
else()
    target_compile_options(minos_public_pack_fixture PRIVATE
        -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME minos_public_pack_fixture
    COMMAND minos_public_pack_fixture
        "${CMAKE_CURRENT_SOURCE_DIR}/fixtures/public-synthetic.ay"
        "${CMAKE_CURRENT_SOURCE_DIR}/fixtures/public-synthetic-trust.toml")
set_tests_properties(minos_public_pack_fixture PROPERTIES
    LABELS "minos;fixture;integration;pack" TIMEOUT 15)

add_executable(minos_replay_execution_result_test
    replay_execution_result_test.cpp)
target_link_libraries(minos_replay_execution_result_test PRIVATE
    minos_model_toml tomlplusplus::tomlplusplus)
target_compile_features(minos_replay_execution_result_test PRIVATE cxx_std_20)
set_target_properties(minos_replay_execution_result_test PROPERTIES
    CXX_EXTENSIONS OFF)
if(AYTHER_CLANG_TIDY_COMMAND)
    set_target_properties(minos_replay_execution_result_test PROPERTIES
        CXX_CLANG_TIDY "${AYTHER_CLANG_TIDY_COMMAND}")
endif()
if(MSVC)
    target_compile_options(minos_replay_execution_result_test PRIVATE
        /W4 /WX /permissive- /EHsc)
else()
    target_compile_options(minos_replay_execution_result_test PRIVATE
        -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME minos_replay_execution_result
    COMMAND minos_replay_execution_result_test)
set_tests_properties(minos_replay_execution_result PROPERTIES
    LABELS "minos;protocol;unit" TIMEOUT 10)

add_executable(minos_integrated_evidence_test integrated_evidence_test.cpp)
target_link_libraries(minos_integrated_evidence_test PRIVATE
    minos_cli minos_model_toml)
target_compile_features(minos_integrated_evidence_test PRIVATE cxx_std_20)
set_target_properties(minos_integrated_evidence_test PROPERTIES CXX_EXTENSIONS OFF)
if(AYTHER_CLANG_TIDY_COMMAND)
    set_target_properties(minos_integrated_evidence_test PROPERTIES
        CXX_CLANG_TIDY "${AYTHER_CLANG_TIDY_COMMAND}")
endif()
if(MSVC)
    target_compile_options(minos_integrated_evidence_test PRIVATE
        /W4 /WX /permissive- /EHsc)
else()
    target_compile_options(minos_integrated_evidence_test PRIVATE
        -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME minos_integrated_evidence COMMAND minos_integrated_evidence_test)
set_tests_properties(minos_integrated_evidence PROPERTIES
    LABELS "minos;evidence;integration" TIMEOUT 20)

if(AYTHER_REQUIRE_AUDIO_QA_ENGINE_PACKAGE)
    add_executable(minos_replay_trace_test replay_trace_test.cpp)
    target_link_libraries(minos_replay_trace_test PRIVATE
        minos_engine_replay)
    target_compile_features(minos_replay_trace_test PRIVATE cxx_std_20)
    set_target_properties(minos_replay_trace_test PROPERTIES
        CXX_EXTENSIONS OFF)
    if(AYTHER_CLANG_TIDY_COMMAND)
        set_target_properties(minos_replay_trace_test PROPERTIES
            CXX_CLANG_TIDY "${AYTHER_CLANG_TIDY_COMMAND}")
    endif()
    if(MSVC)
        target_compile_options(minos_replay_trace_test PRIVATE
            /W4 /WX /permissive- /EHsc)
    else()
        target_compile_options(minos_replay_trace_test PRIVATE
            -Wall -Wextra -Wpedantic -Werror)
    endif()
    add_test(NAME minos_replay_trace COMMAND minos_replay_trace_test)
    set_tests_properties(minos_replay_trace PROPERTIES
        LABELS "minos;trace;unit" TIMEOUT 10)
endif()

if(AYTHER_REQUIRE_AUDIO_QA_ENGINE_PACKAGE AND WIN32)
    add_dependencies(minos ayther_runtime
        minos_public_recording_fixture synthetic_libretro_core)
    add_test(NAME minos_runtime_capabilities
        COMMAND ${CMAKE_COMMAND}
            "-DRUNTIME_EXE=$<TARGET_FILE:ayther_runtime>"
            -DEXPECT_FULL=ON
            -P "${CMAKE_CURRENT_SOURCE_DIR}/runtime_capabilities_test.cmake")
    set_tests_properties(minos_runtime_capabilities PROPERTIES
        LABELS "minos;runtime;contract;integration" TIMEOUT 15)
    # Spec 002 (BR-060, BR-063, BR-067 to BR-069): run_check with the real Runtime, no GPU.
    add_test(NAME minos_public_long_recording_fixture
        COMMAND minos_public_recording_fixture
            "${CMAKE_CURRENT_BINARY_DIR}/fixtures/$<CONFIG>/public-synthetic-long.arp" --long)
    set_tests_properties(minos_public_long_recording_fixture PROPERTIES
        LABELS "minos;fixture" TIMEOUT 30 FIXTURES_SETUP minos_public_recording)
    add_test(NAME minos_public_broken_recording_fixture
        COMMAND minos_public_recording_fixture
            "${CMAKE_CURRENT_BINARY_DIR}/fixtures/$<CONFIG>/public-synthetic-broken.arp" --broken)
    set_tests_properties(minos_public_broken_recording_fixture PROPERTIES
        LABELS "minos;fixture" TIMEOUT 30 FIXTURES_SETUP minos_public_recording)
    add_test(NAME minos_public_rejected_state_recording_fixture
        COMMAND minos_public_recording_fixture
            "${CMAKE_CURRENT_BINARY_DIR}/fixtures/$<CONFIG>/public-synthetic-rejected-state.arp"
            --rejected-state)
    set_tests_properties(minos_public_rejected_state_recording_fixture PROPERTIES
        LABELS "minos;fixture" TIMEOUT 30 FIXTURES_SETUP minos_public_recording)
    add_executable(minos_check_runner_integration_test check_runner_integration_test.cpp)
    target_link_libraries(minos_check_runner_integration_test PRIVATE minos_cli)
    target_compile_features(minos_check_runner_integration_test PRIVATE cxx_std_20)
    set_target_properties(minos_check_runner_integration_test PROPERTIES CXX_EXTENSIONS OFF)
    target_compile_options(minos_check_runner_integration_test PRIVATE
        /W4 /WX /permissive- /EHsc)
    add_custom_command(TARGET minos_check_runner_integration_test POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "$<IF:$<CONFIG:Debug>,${qa_descriptor_toml_dll_debug},${qa_descriptor_toml_dll_release}>"
            "$<TARGET_FILE_DIR:minos_check_runner_integration_test>" VERBATIM)
    add_dependencies(minos_check_runner_integration_test ayther_runtime synthetic_libretro_core)
    add_test(NAME minos_check_runner_integration
        COMMAND minos_check_runner_integration_test
            "$<TARGET_FILE:ayther_runtime>"
            "$<TARGET_FILE:synthetic_libretro_core>"
            "${CMAKE_CURRENT_SOURCE_DIR}/fixtures/public-synthetic.aytest"
            "${CMAKE_CURRENT_BINARY_DIR}/fixtures/$<CONFIG>/public-synthetic.arp"
            "${CMAKE_CURRENT_BINARY_DIR}/fixtures/$<CONFIG>/public-synthetic-long.arp"
            "${CMAKE_CURRENT_BINARY_DIR}/fixtures/$<CONFIG>/public-synthetic-rejected-state.arp"
            "${CMAKE_CURRENT_BINARY_DIR}/check-runner/$<CONFIG>")
    set_tests_properties(minos_check_runner_integration PROPERTIES
        LABELS "minos;cli;runtime;integration"
        TIMEOUT 240 FIXTURES_REQUIRED minos_public_recording
        ENVIRONMENT
            "SDL_AUDIO_DRIVER=dummy;SDL_AUDIO_FREQUENCY=48000;SDL_AUDIO_CHANNELS=2;SDL_AUDIO_DEVICE_SAMPLE_FRAMES=512")
    # Spec 002 (BR-135): a synthetic supervisor speaks protocol 1.1 with the real Runtime.
    add_executable(minos_runtime_session_v11_test runtime_session_v11_test.cpp)
    target_link_libraries(minos_runtime_session_v11_test PRIVATE minos_cli
        minos_transport minos_model_toml)
    target_compile_features(minos_runtime_session_v11_test PRIVATE cxx_std_20)
    set_target_properties(minos_runtime_session_v11_test PROPERTIES CXX_EXTENSIONS OFF)
    target_compile_options(minos_runtime_session_v11_test PRIVATE /W4 /WX /permissive- /EHsc)
    add_custom_command(TARGET minos_runtime_session_v11_test POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "$<IF:$<CONFIG:Debug>,${qa_descriptor_toml_dll_debug},${qa_descriptor_toml_dll_release}>"
            "$<TARGET_FILE_DIR:minos_runtime_session_v11_test>" VERBATIM)
    add_dependencies(minos_runtime_session_v11_test ayther_runtime synthetic_libretro_core)
    add_test(NAME minos_runtime_session_v11
        COMMAND minos_runtime_session_v11_test
            "$<TARGET_FILE:ayther_runtime>"
            "$<TARGET_FILE:synthetic_libretro_core>"
            "${CMAKE_CURRENT_SOURCE_DIR}/fixtures/public-synthetic.aytest"
            "${CMAKE_CURRENT_BINARY_DIR}/fixtures/$<CONFIG>/public-synthetic.arp"
            "${CMAKE_CURRENT_BINARY_DIR}/fixtures/$<CONFIG>/public-synthetic-long.arp"
            "${CMAKE_CURRENT_BINARY_DIR}/runtime-session-v11/$<CONFIG>")
    set_tests_properties(minos_runtime_session_v11 PROPERTIES
        LABELS "minos;runtime;protocol;integration"
        TIMEOUT 120 FIXTURES_REQUIRED minos_public_recording)
    add_executable(minos_protocol_20_rejection_test protocol_20_rejection_test.cpp)
    target_link_libraries(minos_protocol_20_rejection_test PRIVATE minos_cli
        minos_transport minos_model_toml)
    target_compile_features(minos_protocol_20_rejection_test PRIVATE cxx_std_20)
    set_target_properties(minos_protocol_20_rejection_test PROPERTIES CXX_EXTENSIONS OFF)
    target_compile_options(minos_protocol_20_rejection_test PRIVATE /W4 /WX /permissive- /EHsc)
    add_custom_command(TARGET minos_protocol_20_rejection_test POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "$<IF:$<CONFIG:Debug>,${qa_descriptor_toml_dll_debug},${qa_descriptor_toml_dll_release}>"
            "$<TARGET_FILE_DIR:minos_protocol_20_rejection_test>" VERBATIM)
    add_dependencies(minos_protocol_20_rejection_test ayther_runtime synthetic_libretro_core)
    add_test(NAME minos_protocol_20_rejection_t_proto_2_3
        COMMAND minos_protocol_20_rejection_test
            "$<TARGET_FILE:ayther_runtime>"
            "$<TARGET_FILE:synthetic_libretro_core>"
            "${CMAKE_CURRENT_SOURCE_DIR}/fixtures/public-synthetic.aytest"
            "${CMAKE_CURRENT_BINARY_DIR}/t-proto-2-3/$<CONFIG>")
    set_tests_properties(minos_protocol_20_rejection_t_proto_2_3 PROPERTIES
        LABELS "minos;runtime;protocol;integration"
        TIMEOUT 60)
    # Spec 006 (RF-3, RF-4): the Runtime replays a pad timeline from power-on and from a
    # state, records how it compiled it, and still replays a take without material_kind.
    add_executable(minos_runtime_session_timeline_test runtime_session_timeline_test.cpp)
    target_link_libraries(minos_runtime_session_timeline_test PRIVATE minos_cli
        minos_transport minos_model_toml)
    target_compile_features(minos_runtime_session_timeline_test PRIVATE cxx_std_20)
    set_target_properties(minos_runtime_session_timeline_test PROPERTIES CXX_EXTENSIONS OFF)
    target_compile_options(minos_runtime_session_timeline_test PRIVATE
        /W4 /WX /permissive- /EHsc)
    add_custom_command(TARGET minos_runtime_session_timeline_test POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "$<IF:$<CONFIG:Debug>,${qa_descriptor_toml_dll_debug},${qa_descriptor_toml_dll_release}>"
            "$<TARGET_FILE_DIR:minos_runtime_session_timeline_test>" VERBATIM)
    add_dependencies(minos_runtime_session_timeline_test ayther_runtime synthetic_libretro_core)
    add_test(NAME minos_runtime_session_timeline
        COMMAND minos_runtime_session_timeline_test
            "$<TARGET_FILE:ayther_runtime>"
            "$<TARGET_FILE:synthetic_libretro_core>"
            "${CMAKE_CURRENT_SOURCE_DIR}/fixtures/public-synthetic.aytest"
            "${CMAKE_CURRENT_BINARY_DIR}/fixtures/$<CONFIG>/public-synthetic.arp"
            "${CMAKE_CURRENT_BINARY_DIR}/fixtures/$<CONFIG>/public-synthetic.state"
            "${CMAKE_CURRENT_BINARY_DIR}/runtime-session-timeline/$<CONFIG>")
    set_tests_properties(minos_runtime_session_timeline PROPERTIES
        LABELS "minos;runtime;protocol;integration;minos-integration"
        TIMEOUT 120 FIXTURES_REQUIRED minos_public_recording)
    # Spec 002 (BR-139, BR-155): checkpoints and oracle O3 with the Engine session.
    add_executable(minos_checkpoint_recovery_test checkpoint_recovery_test.cpp
        "${PROJECT_SOURCE_DIR}/src/qa_inspection.cpp")
    target_include_directories(minos_checkpoint_recovery_test PRIVATE
        "${PROJECT_SOURCE_DIR}/src")
    target_link_libraries(minos_checkpoint_recovery_test PRIVATE
        minos_engine_replay ayther_replay_inspection Ayther::engine)
    target_compile_features(minos_checkpoint_recovery_test PRIVATE cxx_std_20)
    set_target_properties(minos_checkpoint_recovery_test PROPERTIES CXX_EXTENSIONS OFF)
    target_compile_options(minos_checkpoint_recovery_test PRIVATE /W4 /WX /permissive- /EHsc)
    add_custom_command(TARGET minos_checkpoint_recovery_test POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "$<TARGET_RUNTIME_DLLS:minos_checkpoint_recovery_test>"
            "$<TARGET_FILE_DIR:minos_checkpoint_recovery_test>"
        COMMAND_EXPAND_LISTS VERBATIM)
    add_dependencies(minos_checkpoint_recovery_test synthetic_libretro_core)
    add_test(NAME minos_checkpoint_recovery
        COMMAND minos_checkpoint_recovery_test
            "$<TARGET_FILE:synthetic_libretro_core>"
            "${CMAKE_CURRENT_SOURCE_DIR}/fixtures/public-synthetic.aytest"
            "${CMAKE_CURRENT_BINARY_DIR}/fixtures/$<CONFIG>/public-synthetic-600.arp")
    set_tests_properties(minos_checkpoint_recovery PROPERTIES
        LABELS "minos;replay_inspection;integration" TIMEOUT 300
        FIXTURES_REQUIRED minos_public_recording)
    # Spec 002 (BR-137 to BR-151): the inspection in the Runtime loop, no GPU.
    add_executable(minos_runtime_inspection_session_test runtime_inspection_session_test.cpp)
    target_link_libraries(minos_runtime_inspection_session_test PRIVATE minos_cli
        minos_transport minos_model_toml)
    target_compile_features(minos_runtime_inspection_session_test PRIVATE cxx_std_20)
    set_target_properties(minos_runtime_inspection_session_test PROPERTIES
        CXX_EXTENSIONS OFF)
    target_compile_options(minos_runtime_inspection_session_test PRIVATE
        /W4 /WX /permissive- /EHsc)
    add_custom_command(TARGET minos_runtime_inspection_session_test POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "$<IF:$<CONFIG:Debug>,${qa_descriptor_toml_dll_debug},${qa_descriptor_toml_dll_release}>"
            "$<TARGET_FILE_DIR:minos_runtime_inspection_session_test>" VERBATIM)
    add_dependencies(minos_runtime_inspection_session_test ayther_runtime
        synthetic_libretro_core minos_public_recording_fixture)
    add_test(NAME minos_runtime_inspection_session
        COMMAND minos_runtime_inspection_session_test
            "$<TARGET_FILE:ayther_runtime>"
            "$<TARGET_FILE:synthetic_libretro_core>"
            "${CMAKE_CURRENT_SOURCE_DIR}/fixtures/public-synthetic.aytest"
            "$<TARGET_FILE:minos_public_recording_fixture>"
            "${CMAKE_CURRENT_BINARY_DIR}/runtime-inspection/$<CONFIG>")
    set_tests_properties(minos_runtime_inspection_session PROPERTIES
        LABELS "minos;runtime;replay_inspection;integration;minos-integration" TIMEOUT 300)
    # Spec 002 (BR-058): validation before admission with the real Runtime, no GPU.
    add_test(NAME minos_check_preflight_integration
        COMMAND ${CMAKE_COMMAND}
            "-DCHECK_EXE=$<TARGET_FILE:minos>"
            "-DRUNTIME_EXE=$<TARGET_FILE:ayther_runtime>"
            "-DCORE_DLL=$<TARGET_FILE:synthetic_libretro_core>"
            "-DNON_CORE_DLL=$<TARGET_FILE:non_libretro_library>"
            "-DROM_FILE=${CMAKE_CURRENT_SOURCE_DIR}/fixtures/public-synthetic.aytest"
            "-DTAKE_FILE=${CMAKE_CURRENT_BINARY_DIR}/fixtures/$<CONFIG>/public-synthetic.arp"
            "-DBROKEN_TAKE_FILE=${CMAKE_CURRENT_BINARY_DIR}/fixtures/$<CONFIG>/public-synthetic-broken.arp"
            "-DTIMELINE_STATE_FILE=${CMAKE_CURRENT_BINARY_DIR}/fixtures/$<CONFIG>/public-synthetic.state"
            "-DFIXTURES=${CMAKE_CURRENT_SOURCE_DIR}/fixtures"
            "-DTEST_ROOT=${CMAKE_CURRENT_BINARY_DIR}/check-preflight/$<CONFIG>"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/check_preflight_integration_test.cmake")
    set_tests_properties(minos_check_preflight_integration PROPERTIES
        LABELS "minos;cli;runtime;integration"
        TIMEOUT 180 FIXTURES_REQUIRED minos_public_recording
        ENVIRONMENT
            "SDL_AUDIO_DRIVER=dummy;SDL_AUDIO_FREQUENCY=48000;SDL_AUDIO_CHANNELS=2;SDL_AUDIO_DEVICE_SAMPLE_FRAMES=512")
    add_test(NAME minos_prefix_migration_t_ren_3
        COMMAND ${CMAKE_COMMAND}
            "-DCHECK_EXE=$<TARGET_FILE:minos>"
            "-DRUNTIME_EXE=$<TARGET_FILE:ayther_runtime>"
            "-DCORE_DLL=$<TARGET_FILE:synthetic_libretro_core>"
            "-DNON_CORE_DLL=$<TARGET_FILE:non_libretro_library>"
            "-DROM_FILE=${CMAKE_CURRENT_SOURCE_DIR}/fixtures/public-synthetic.aytest"
            "-DTAKE_FILE=${CMAKE_CURRENT_BINARY_DIR}/fixtures/$<CONFIG>/public-synthetic.arp"
            "-DTEST_ROOT=${CMAKE_CURRENT_BINARY_DIR}/t-ren-3/$<CONFIG>"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/t_ren_3_prefix_test.cmake")
    set_tests_properties(minos_prefix_migration_t_ren_3 PROPERTIES
        LABELS "minos;cli;runtime;integration;contract"
        TIMEOUT 180 FIXTURES_REQUIRED minos_public_recording
        ENVIRONMENT
            "SDL_AUDIO_DRIVER=dummy;SDL_AUDIO_FREQUENCY=48000;SDL_AUDIO_CHANNELS=2;SDL_AUDIO_DEVICE_SAMPLE_FRAMES=512")
    # Spec 002 (BR-056): the pack probe with a valid, an unverified and a corrupt pack.
    add_test(NAME minos_runtime_pack_probe
        COMMAND ${CMAKE_COMMAND}
            "-DRUNTIME_EXE=$<TARGET_FILE:ayther_runtime>"
            "-DFIXTURES=${CMAKE_CURRENT_SOURCE_DIR}/fixtures"
            "-DWORK=${CMAKE_CURRENT_BINARY_DIR}/pack-probe/$<CONFIG>"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/runtime_pack_probe_test.cmake")
    set_tests_properties(minos_runtime_pack_probe PROPERTIES
        LABELS "minos;runtime;contract;integration" TIMEOUT 60)
    # Spec 002 (BR-055): the core probe with the synthetic core and a non-libretro DLL.
    add_test(NAME minos_runtime_probe_integration
        COMMAND minos_runtime_probe_test
            "$<TARGET_FILE:ayther_runtime>"
            "$<TARGET_FILE:synthetic_libretro_core>"
            "$<TARGET_FILE:non_libretro_library>"
            "${CMAKE_CURRENT_SOURCE_DIR}/fixtures/public-synthetic.aytest"
            "${CMAKE_CURRENT_SOURCE_DIR}/fixtures")
    set_tests_properties(minos_runtime_probe_integration PROPERTIES
        LABELS "minos;cli;runtime;integration" TIMEOUT 60)
    add_test(NAME minos_real_replay_integration
        COMMAND ${CMAKE_COMMAND}
            "-DCHECK_EXE=$<TARGET_FILE:minos>"
            "-DRUNTIME_EXE=$<TARGET_FILE:ayther_runtime>"
            "-DCORE_DLL=$<TARGET_FILE:synthetic_libretro_core>"
            "-DROM_FILE=${CMAKE_CURRENT_SOURCE_DIR}/fixtures/public-synthetic.aytest"
            "-DPACK_FILE=${CMAKE_CURRENT_SOURCE_DIR}/fixtures/public-synthetic.ay"
            "-DTRUST_REGISTRY=${CMAKE_CURRENT_SOURCE_DIR}/fixtures/public-synthetic-trust.toml"
            "-DTAKE_FILE=${CMAKE_CURRENT_BINARY_DIR}/fixtures/$<CONFIG>/public-synthetic.arp"
            "-DBROKEN_TAKE_FILE=${CMAKE_CURRENT_BINARY_DIR}/fixtures/$<CONFIG>/public-synthetic-rejected-state.arp"
            "-DTEST_ROOT=${CMAKE_CURRENT_BINARY_DIR}/real-replay/$<CONFIG>"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/real_replay_integration_test.cmake")
    set_tests_properties(minos_real_replay_integration PROPERTIES
        LABELS "minos;cli;runtime;engine;integration;minos-integration"
        TIMEOUT 45 FIXTURES_REQUIRED minos_public_recording
        ENVIRONMENT
            "SDL_AUDIO_DRIVER=dummy;SDL_AUDIO_FREQUENCY=48000;SDL_AUDIO_CHANNELS=2;SDL_AUDIO_DEVICE_SAMPLE_FRAMES=512")

    if(AYTHER_ENABLE_GPU_TESTS)
        add_test(NAME minos_visible_replay_integration
            COMMAND ${CMAKE_COMMAND}
                "-DCHECK_EXE=$<TARGET_FILE:minos>"
                "-DRUNTIME_EXE=$<TARGET_FILE:ayther_runtime>"
                "-DCORE_DLL=$<TARGET_FILE:synthetic_libretro_core>"
                "-DROM_FILE=${CMAKE_CURRENT_SOURCE_DIR}/fixtures/public-synthetic.aytest"
                "-DPACK_FILE=${CMAKE_CURRENT_SOURCE_DIR}/fixtures/public-synthetic.ay"
                "-DTRUST_REGISTRY=${CMAKE_CURRENT_SOURCE_DIR}/fixtures/public-synthetic-trust.toml"
                "-DTAKE_FILE=${CMAKE_CURRENT_BINARY_DIR}/fixtures/$<CONFIG>/public-synthetic.arp"
                "-DBROKEN_TAKE_FILE=${CMAKE_CURRENT_BINARY_DIR}/fixtures/$<CONFIG>/public-synthetic-rejected-state.arp"
                "-DTEST_ROOT=${CMAKE_CURRENT_BINARY_DIR}/visible-replay/$<CONFIG>"
                "-DFIXTURE_EXE=$<TARGET_FILE:minos_public_recording_fixture>"
                -P "${CMAKE_CURRENT_SOURCE_DIR}/visible_replay_integration_test.cmake")
        set_tests_properties(minos_visible_replay_integration PROPERTIES
            LABELS "minos;gpu;integration" TIMEOUT 90 RUN_SERIAL TRUE
            FIXTURES_REQUIRED minos_public_recording)
        # Spec 002 (BR-144 to BR-148, BR-153, BR-154): the visible inspection with simulated
        # events, through a synthetic supervisor.
        add_executable(minos_visible_inspection_test runtime_visible_inspection_test.cpp)
        target_link_libraries(minos_visible_inspection_test PRIVATE minos_cli
            minos_transport minos_model_toml)
        target_compile_features(minos_visible_inspection_test PRIVATE cxx_std_20)
        set_target_properties(minos_visible_inspection_test PROPERTIES CXX_EXTENSIONS OFF)
        target_compile_options(minos_visible_inspection_test PRIVATE
            /W4 /WX /permissive- /EHsc)
        add_custom_command(TARGET minos_visible_inspection_test POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
                "$<IF:$<CONFIG:Debug>,${qa_descriptor_toml_dll_debug},${qa_descriptor_toml_dll_release}>"
                "$<TARGET_FILE_DIR:minos_visible_inspection_test>" VERBATIM)
        add_dependencies(minos_visible_inspection_test ayther_runtime synthetic_libretro_core
            minos_public_recording_fixture)
        add_test(NAME minos_visible_inspection_integration
            COMMAND minos_visible_inspection_test
                "$<TARGET_FILE:ayther_runtime>"
                "$<TARGET_FILE:synthetic_libretro_core>"
                "${CMAKE_CURRENT_SOURCE_DIR}/fixtures/public-synthetic.aytest"
                "$<TARGET_FILE:minos_public_recording_fixture>"
                "${CMAKE_CURRENT_BINARY_DIR}/visible-inspection/$<CONFIG>")
        set_tests_properties(minos_visible_inspection_integration PROPERTIES
            LABELS "minos;gpu;integration;replay_inspection" TIMEOUT 300 RUN_SERIAL TRUE)
        # Spec 002 (BR-156): the measurements of plan §8 on the reference equipment. Not a
        # ctest: it is run by hand on an idle machine and its table goes to evidence/perf.md.
        add_executable(minos_inspection_measurement inspection_measurement.cpp)
        target_link_libraries(minos_inspection_measurement PRIVATE minos_cli
            minos_transport minos_model_toml ayther_replay_inspection)
        target_compile_features(minos_inspection_measurement PRIVATE cxx_std_20)
        set_target_properties(minos_inspection_measurement PROPERTIES CXX_EXTENSIONS OFF)
        target_compile_options(minos_inspection_measurement PRIVATE /W4 /WX /permissive- /EHsc)
        add_custom_command(TARGET minos_inspection_measurement POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
                "$<IF:$<CONFIG:Debug>,${qa_descriptor_toml_dll_debug},${qa_descriptor_toml_dll_release}>"
                "$<TARGET_FILE_DIR:minos_inspection_measurement>" VERBATIM)
        # BR-156 (DI-11): the measurement drives a real take (Toma 3) with its pack, zones and
        # rate; the dry run checks the plan without timing anything.
        add_test(NAME minos_inspection_measurement_plan
            COMMAND minos_inspection_measurement
                "$<TARGET_FILE:ayther_runtime>"
                "$<TARGET_FILE:synthetic_libretro_core>"
                "${CMAKE_CURRENT_SOURCE_DIR}/fixtures/public-synthetic.aytest"
                "$<TARGET_FILE:minos_public_recording_fixture>"
                "${CMAKE_CURRENT_BINARY_DIR}/inspection-measurement-plan/$<CONFIG>"
                --take "${CMAKE_CURRENT_BINARY_DIR}/fixtures/$<CONFIG>/public-synthetic-600.arp"
                --zones 100,300,500 --fps 59.922743 --core-option region=us
                --pack "${CMAKE_CURRENT_SOURCE_DIR}/fixtures/public-synthetic.ay"
                --trust-registry "${CMAKE_CURRENT_SOURCE_DIR}/fixtures/public-synthetic-trust.toml"
                --dry-run)
        set_tests_properties(minos_inspection_measurement_plan PROPERTIES
            LABELS "minos;perf;unit" TIMEOUT 30 FIXTURES_REQUIRED minos_public_recording
            PASS_REGULAR_EXPRESSION
                "plan take_frames=600 zones=100,300,500 fps=59.9227 pack=yes trust=yes core_options=1")
    endif()

    set(minos_LEGACY_RUNTIME "" CACHE FILEPATH
        "Historical Runtime executable used by the QA compatibility test")
    if(minos_LEGACY_RUNTIME AND
       EXISTS "${minos_LEGACY_RUNTIME}")
        add_test(NAME minos_legacy_runtime_cli
            COMMAND ${CMAKE_COMMAND}
                "-DCHECK_EXE=$<TARGET_FILE:minos>"
                "-DLEGACY_RUNTIME_EXE=${minos_LEGACY_RUNTIME}"
                "-DCORE_DLL=$<TARGET_FILE:synthetic_libretro_core>"
                "-DROM_FILE=${CMAKE_CURRENT_SOURCE_DIR}/fixtures/public-synthetic.aytest"
                "-DPACK_FILE=${CMAKE_CURRENT_SOURCE_DIR}/fixtures/public-synthetic.ay"
                "-DTRUST_REGISTRY=${CMAKE_CURRENT_SOURCE_DIR}/fixtures/public-synthetic-trust.toml"
                "-DTAKE_FILE=${CMAKE_CURRENT_BINARY_DIR}/fixtures/$<CONFIG>/public-synthetic.arp"
                "-DTEST_ROOT=${CMAKE_CURRENT_BINARY_DIR}/legacy-runtime/$<CONFIG>"
                -P "${CMAKE_CURRENT_SOURCE_DIR}/legacy_runtime_cli_test.cmake")
        set_tests_properties(minos_legacy_runtime_cli PROPERTIES
            LABELS "minos;cli;runtime;compatibility;integration"
            TIMEOUT 20 FIXTURES_REQUIRED minos_public_recording)
    endif()
endif()
add_executable(minos_model_test model_test.cpp)
target_link_libraries(minos_model_test PRIVATE minos_model_toml)
set_target_properties(minos_model_test PROPERTIES CXX_EXTENSIONS OFF)
if(AYTHER_CLANG_TIDY_COMMAND)
    set_target_properties(minos_model_test PROPERTIES
        CXX_CLANG_TIDY "${AYTHER_CLANG_TIDY_COMMAND}")
endif()
if(MSVC)
    target_compile_options(minos_model_test PRIVATE /W4 /WX /permissive- /EHsc)
else()
    target_compile_options(minos_model_test PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()
if(WIN32)
    # The pinned package exports an UNKNOWN library target, so runtime DLLs are explicit.
    find_file(qa_toml_dll_release NAMES tomlplusplus-3.dll
        PATHS "${tomlplusplus_DIR}/../../bin" NO_DEFAULT_PATH REQUIRED)
    find_file(qa_toml_dll_debug NAMES tomlplusplus-3.dll
        PATHS "${tomlplusplus_DIR}/../../debug/bin" NO_DEFAULT_PATH REQUIRED)
    add_custom_command(TARGET minos_model_test POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "$<IF:$<CONFIG:Debug>,${qa_toml_dll_debug},${qa_toml_dll_release}>"
            "$<TARGET_FILE_DIR:minos_model_test>" VERBATIM)
endif()
foreach(mode IN ITEMS request run reject)
    add_test(NAME minos_model_${mode} COMMAND minos_model_test "${mode}")
    set_tests_properties(minos_model_${mode} PROPERTIES LABELS "minos;contract" TIMEOUT 10)
endforeach()

set(minos_required_ctest_families
    "minos,unit,contract,integration,limits,protocol,fixture,minos-integration")
add_test(NAME minos_required_ctest_families
    COMMAND ${CMAKE_COMMAND}
        "-DQA_BUILD_DIRECTORY=${CMAKE_BINARY_DIR}"
        "-DQA_CTEST_COMMAND=${CMAKE_CTEST_COMMAND}"
        "-DQA_CONFIGURATION=$<CONFIG>"
        "-DQA_REQUIRED_FAMILIES=${minos_required_ctest_families}"
        -P "${CMAKE_CURRENT_LIST_DIR}/../../tools/check_ctest_families.cmake")
set_tests_properties(minos_required_ctest_families PROPERTIES
    LABELS "minos;contract" TIMEOUT 30)

add_test(NAME minos_required_ctest_family_empty
    COMMAND ${CMAKE_COMMAND}
        "-DQA_BUILD_DIRECTORY=${CMAKE_BINARY_DIR}"
        "-DQA_CTEST_COMMAND=${CMAKE_CTEST_COMMAND}"
        "-DQA_CONFIGURATION=$<CONFIG>"
        -DQA_REQUIRED_FAMILIES=minos_family_that_must_not_exist
        -P "${CMAKE_CURRENT_LIST_DIR}/../../tools/check_ctest_families.cmake")
set_tests_properties(minos_required_ctest_family_empty PROPERTIES
    LABELS "minos;contract" TIMEOUT 30 WILL_FAIL TRUE)

foreach(model IN ITEMS reference fact mix audio initial_state coverage capabilities)
    add_executable(minos_${model}_model_test ${model}_model_test.cpp)
    target_link_libraries(minos_${model}_model_test PRIVATE minos_domain)
    set_target_properties(minos_${model}_model_test PROPERTIES CXX_EXTENSIONS OFF)
    if(AYTHER_CLANG_TIDY_COMMAND)
        set_target_properties(minos_${model}_model_test PROPERTIES
            CXX_CLANG_TIDY "${AYTHER_CLANG_TIDY_COMMAND}")
    endif()
    if(MSVC)
        target_compile_options(minos_${model}_model_test PRIVATE /W4 /WX /permissive- /EHsc)
    else()
        target_compile_options(minos_${model}_model_test PRIVATE -Wall -Wextra -Wpedantic -Werror)
    endif()
    add_test(NAME minos_${model}_model COMMAND minos_${model}_model_test)
    set_tests_properties(minos_${model}_model PROPERTIES LABELS "minos;contract" TIMEOUT 10)
endforeach()

add_executable(minos_code_rename_table_test code_rename_table_test.cpp)
target_link_libraries(minos_code_rename_table_test PRIVATE minos_domain)
target_compile_features(minos_code_rename_table_test PRIVATE cxx_std_20)
set_target_properties(minos_code_rename_table_test PROPERTIES CXX_EXTENSIONS OFF)
if(AYTHER_CLANG_TIDY_COMMAND)
    set_target_properties(minos_code_rename_table_test PROPERTIES
        CXX_CLANG_TIDY "${AYTHER_CLANG_TIDY_COMMAND}")
endif()
if(MSVC)
    target_compile_options(minos_code_rename_table_test PRIVATE /W4 /WX /permissive- /EHsc)
else()
    target_compile_options(minos_code_rename_table_test PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME minos_code_rename_table COMMAND minos_code_rename_table_test)
set_tests_properties(minos_code_rename_table PROPERTIES LABELS "minos;unit;contract" TIMEOUT 10)

add_executable(minos_mock_v11_runtime mock_v11_runtime.cpp)
target_compile_features(minos_mock_v11_runtime PRIVATE cxx_std_20)
set_target_properties(minos_mock_v11_runtime PROPERTIES CXX_EXTENSIONS OFF)
if(MSVC)
    target_compile_options(minos_mock_v11_runtime PRIVATE /W4 /WX /permissive- /EHsc)
else()
    target_compile_options(minos_mock_v11_runtime PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()
# Minos launches Runtime processes only on Windows (runtime_process.cpp).
if(WIN32)
    add_test(NAME minos_protocol_v1_rejected_t_proto_1
        COMMAND ${CMAKE_COMMAND}
            "-DCHECK_EXE=$<TARGET_FILE:minos>"
            "-DMOCK_RUNTIME_EXE=$<TARGET_FILE:minos_mock_v11_runtime>"
            "-DTEST_ROOT=${CMAKE_CURRENT_BINARY_DIR}/t-proto-1/$<CONFIG>"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/t_proto_1_test.cmake")
    set_tests_properties(minos_protocol_v1_rejected_t_proto_1 PROPERTIES
        LABELS "minos;cli;protocol;contract" TIMEOUT 30)
endif()

add_executable(minos_legacy_v1_reader_test legacy_v1_reader_test.cpp)
target_link_libraries(minos_legacy_v1_reader_test PRIVATE minos_cli minos_evidence minos_model_toml minos_domain)
target_compile_features(minos_legacy_v1_reader_test PRIVATE cxx_std_20)
set_target_properties(minos_legacy_v1_reader_test PROPERTIES CXX_EXTENSIONS OFF)
if(MSVC)
    target_compile_options(minos_legacy_v1_reader_test PRIVATE /W4 /WX /permissive- /EHsc)
else()
    target_compile_options(minos_legacy_v1_reader_test PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME minos_legacy_v1_reader
    COMMAND minos_legacy_v1_reader_test "${PROJECT_SOURCE_DIR}/tests/fixtures/evidence-v1")
set_tests_properties(minos_legacy_v1_reader PROPERTIES
    LABELS "minos;evidence;unit;contract" TIMEOUT 15)

add_test(NAME minos_legacy_v1_cli
    COMMAND ${CMAKE_COMMAND}
        "-DCHECK_EXE=$<TARGET_FILE:minos>"
        "-DWAV_EXPORT_EXE=$<TARGET_FILE:minos_wav_export>"
        "-DEVIDENCE_V1_ROOT=${PROJECT_SOURCE_DIR}/tests/fixtures/evidence-v1"
        "-DQUERY_INDEX=${CMAKE_CURRENT_SOURCE_DIR}/event_audio_query_index.toml"
        "-DTEST_ROOT=${CMAKE_CURRENT_BINARY_DIR}/t-leg-cli/$<CONFIG>"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/t_leg_cli_test.cmake")
set_tests_properties(minos_legacy_v1_cli PROPERTIES
    LABELS "minos;evidence;cli;integration;contract" TIMEOUT 30)

add_test(NAME minos_residual_names_t_ren_1
    COMMAND ${CMAKE_COMMAND}
        "-DRUNTIME_SOURCE_DIR=${PROJECT_SOURCE_DIR}"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/t_ren_1_residual_names_test.cmake")
set_tests_properties(minos_residual_names_t_ren_1 PROPERTIES
    LABELS "minos;contract" TIMEOUT 15)

add_test(NAME minos_describe_contract
    COMMAND ${CMAKE_COMMAND}
        "-DCHECK_EXE=$<TARGET_FILE:minos>"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/describe_contract_test.cmake")
set_tests_properties(minos_describe_contract PROPERTIES
    LABELS "minos;cli;contract" TIMEOUT 15)

add_executable(minos_preflight_split_test preflight_split_test.cpp)
target_link_libraries(minos_preflight_split_test PRIVATE minos_cli minos_materials minos_domain)
target_compile_features(minos_preflight_split_test PRIVATE cxx_std_20)
set_target_properties(minos_preflight_split_test PROPERTIES CXX_EXTENSIONS OFF)
if(MSVC)
    target_compile_options(minos_preflight_split_test PRIVATE /W4 /WX /permissive- /EHsc)
else()
    target_compile_options(minos_preflight_split_test PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME minos_preflight_split COMMAND minos_preflight_split_test)
set_tests_properties(minos_preflight_split PROPERTIES
    LABELS "minos;unit;contract" TIMEOUT 15)

add_test(NAME minos_validate_cli
    COMMAND ${CMAKE_COMMAND}
        "-DCHECK_EXE=$<TARGET_FILE:minos>"
        "-DTEST_ROOT=${CMAKE_CURRENT_BINARY_DIR}/validate-cli/$<CONFIG>"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/validate_cli_test.cmake")
set_tests_properties(minos_validate_cli PROPERTIES
    LABELS "minos;cli;contract" TIMEOUT 30)

add_test(NAME minos_serve_contract
    COMMAND ${CMAKE_COMMAND}
        "-DCHECK_EXE=$<TARGET_FILE:minos>"
        "-DTEST_ROOT=${CMAKE_CURRENT_BINARY_DIR}/serve-contract/$<CONFIG>"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/serve_contract_test.cmake")
set_tests_properties(minos_serve_contract PROPERTIES
    LABELS "minos;cli;contract" TIMEOUT 30)

add_executable(minos_serve_session_test serve_session_test.cpp)
target_link_libraries(minos_serve_session_test PRIVATE minos_cli minos_materials minos_domain)
target_compile_features(minos_serve_session_test PRIVATE cxx_std_20)
set_target_properties(minos_serve_session_test PROPERTIES CXX_EXTENSIONS OFF)
if(MSVC)
    target_compile_options(minos_serve_session_test PRIVATE /W4 /WX /permissive- /EHsc)
else()
    target_compile_options(minos_serve_session_test PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME minos_serve_session COMMAND minos_serve_session_test)
set_tests_properties(minos_serve_session PROPERTIES
    LABELS "minos;unit;contract" TIMEOUT 15)

add_executable(minos_assignment_inventory_summary_test
    assignment_inventory_summary_test.cpp)
target_link_libraries(minos_assignment_inventory_summary_test PRIVATE
    minos_domain)
target_compile_features(minos_assignment_inventory_summary_test PRIVATE
    cxx_std_20)
set_target_properties(minos_assignment_inventory_summary_test PROPERTIES
    CXX_EXTENSIONS OFF)
if(AYTHER_CLANG_TIDY_COMMAND)
    set_target_properties(minos_assignment_inventory_summary_test PROPERTIES
        CXX_CLANG_TIDY "${AYTHER_CLANG_TIDY_COMMAND}")
endif()
if(MSVC)
    target_compile_options(minos_assignment_inventory_summary_test PRIVATE
        /W4 /WX /permissive- /EHsc)
else()
    target_compile_options(minos_assignment_inventory_summary_test PRIVATE
        -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME minos_assignment_inventory_summary
    COMMAND minos_assignment_inventory_summary_test)
set_tests_properties(minos_assignment_inventory_summary PROPERTIES
    LABELS "minos;unit" TIMEOUT 10)

add_executable(minos_assignment_stage_coverage_test
    assignment_stage_coverage_test.cpp)
target_link_libraries(minos_assignment_stage_coverage_test PRIVATE
    minos_domain)
target_compile_features(minos_assignment_stage_coverage_test PRIVATE
    cxx_std_20)
set_target_properties(minos_assignment_stage_coverage_test PROPERTIES
    CXX_EXTENSIONS OFF)
if(AYTHER_CLANG_TIDY_COMMAND)
    set_target_properties(minos_assignment_stage_coverage_test PROPERTIES
        CXX_CLANG_TIDY "${AYTHER_CLANG_TIDY_COMMAND}")
endif()
if(MSVC)
    target_compile_options(minos_assignment_stage_coverage_test PRIVATE
        /W4 /WX /permissive- /EHsc)
else()
    target_compile_options(minos_assignment_stage_coverage_test PRIVATE
        -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME minos_assignment_stage_coverage
    COMMAND minos_assignment_stage_coverage_test)
set_tests_properties(minos_assignment_stage_coverage PROPERTIES
    LABELS "minos;unit" TIMEOUT 10)

add_executable(minos_assignment_pending_report_test
    assignment_pending_report_test.cpp)
target_link_libraries(minos_assignment_pending_report_test PRIVATE
    minos_domain)
target_compile_features(minos_assignment_pending_report_test PRIVATE
    cxx_std_20)
set_target_properties(minos_assignment_pending_report_test PROPERTIES
    CXX_EXTENSIONS OFF)
if(AYTHER_CLANG_TIDY_COMMAND)
    set_target_properties(minos_assignment_pending_report_test PROPERTIES
        CXX_CLANG_TIDY "${AYTHER_CLANG_TIDY_COMMAND}")
endif()
if(MSVC)
    target_compile_options(minos_assignment_pending_report_test PRIVATE
        /W4 /WX /permissive- /EHsc)
else()
    target_compile_options(minos_assignment_pending_report_test PRIVATE
        -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME minos_assignment_pending_report
    COMMAND minos_assignment_pending_report_test)
set_tests_properties(minos_assignment_pending_report PROPERTIES
    LABELS "minos;unit" TIMEOUT 10)

add_executable(minos_assignment_coverage_aggregation_test
    assignment_coverage_aggregation_test.cpp)
target_link_libraries(minos_assignment_coverage_aggregation_test PRIVATE
    minos_domain)
target_compile_features(minos_assignment_coverage_aggregation_test PRIVATE
    cxx_std_20)
set_target_properties(minos_assignment_coverage_aggregation_test PROPERTIES
    CXX_EXTENSIONS OFF)
if(AYTHER_CLANG_TIDY_COMMAND)
    set_target_properties(minos_assignment_coverage_aggregation_test PROPERTIES
        CXX_CLANG_TIDY "${AYTHER_CLANG_TIDY_COMMAND}")
endif()
if(MSVC)
    target_compile_options(minos_assignment_coverage_aggregation_test PRIVATE
        /W4 /WX /permissive- /EHsc)
else()
    target_compile_options(minos_assignment_coverage_aggregation_test PRIVATE
        -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME minos_assignment_coverage_aggregation
    COMMAND minos_assignment_coverage_aggregation_test)
set_tests_properties(minos_assignment_coverage_aggregation PROPERTIES
    LABELS "minos;unit" TIMEOUT 10)

add_executable(minos_trace_query_test trace_query_test.cpp)
target_link_libraries(minos_trace_query_test PRIVATE minos_domain)
target_compile_features(minos_trace_query_test PRIVATE cxx_std_20)
set_target_properties(minos_trace_query_test PROPERTIES CXX_EXTENSIONS OFF)
if(AYTHER_CLANG_TIDY_COMMAND)
    set_target_properties(minos_trace_query_test PROPERTIES
        CXX_CLANG_TIDY "${AYTHER_CLANG_TIDY_COMMAND}")
endif()
if(MSVC)
    target_compile_options(minos_trace_query_test PRIVATE
        /W4 /WX /permissive- /EHsc)
else()
    target_compile_options(minos_trace_query_test PRIVATE
        -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME minos_trace_query COMMAND minos_trace_query_test)
set_tests_properties(minos_trace_query PROPERTIES
    LABELS "minos;unit" TIMEOUT 10)

add_executable(minos_coexistence_query_test coexistence_query_test.cpp)
target_link_libraries(minos_coexistence_query_test PRIVATE
    minos_domain)
target_compile_features(minos_coexistence_query_test PRIVATE cxx_std_20)
set_target_properties(minos_coexistence_query_test PROPERTIES
    CXX_EXTENSIONS OFF)
if(AYTHER_CLANG_TIDY_COMMAND)
    set_target_properties(minos_coexistence_query_test PROPERTIES
        CXX_CLANG_TIDY "${AYTHER_CLANG_TIDY_COMMAND}")
endif()
if(MSVC)
    target_compile_options(minos_coexistence_query_test PRIVATE
        /W4 /WX /permissive- /EHsc)
else()
    target_compile_options(minos_coexistence_query_test PRIVATE
        -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME minos_coexistence_query
    COMMAND minos_coexistence_query_test)
set_tests_properties(minos_coexistence_query PROPERTIES
    LABELS "minos;unit" TIMEOUT 10)

add_executable(minos_runtime_reference_comparison_test
    runtime_reference_comparison_test.cpp)
target_link_libraries(minos_runtime_reference_comparison_test PRIVATE
    minos_domain)
target_compile_features(minos_runtime_reference_comparison_test PRIVATE
    cxx_std_20)
set_target_properties(minos_runtime_reference_comparison_test PROPERTIES
    CXX_EXTENSIONS OFF)
if(AYTHER_CLANG_TIDY_COMMAND)
    set_target_properties(minos_runtime_reference_comparison_test PROPERTIES
        CXX_CLANG_TIDY "${AYTHER_CLANG_TIDY_COMMAND}")
endif()
if(MSVC)
    target_compile_options(minos_runtime_reference_comparison_test PRIVATE
        /W4 /WX /permissive- /EHsc)
else()
    target_compile_options(minos_runtime_reference_comparison_test PRIVATE
        -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME minos_runtime_reference_comparison
    COMMAND minos_runtime_reference_comparison_test)
set_tests_properties(minos_runtime_reference_comparison PROPERTIES
    LABELS "minos;contract" TIMEOUT 10)

add_executable(minos_pinned_take_test pinned_take_test.cpp)
target_link_libraries(minos_pinned_take_test PRIVATE
    minos_materials)
target_compile_features(minos_pinned_take_test PRIVATE cxx_std_20)
set_target_properties(minos_pinned_take_test PROPERTIES CXX_EXTENSIONS OFF)
if(AYTHER_CLANG_TIDY_COMMAND)
    set_target_properties(minos_pinned_take_test PROPERTIES
        CXX_CLANG_TIDY "${AYTHER_CLANG_TIDY_COMMAND}")
endif()
if(MSVC)
    target_compile_options(minos_pinned_take_test PRIVATE
        /W4 /WX /permissive- /EHsc)
else()
    target_compile_options(minos_pinned_take_test PRIVATE
        -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME minos_pinned_take COMMAND minos_pinned_take_test)
set_tests_properties(minos_pinned_take PROPERTIES
    LABELS "minos;unit" TIMEOUT 10)

add_executable(minos_pinned_pack_test pinned_pack_test.cpp)
target_link_libraries(minos_pinned_pack_test PRIVATE
    minos_materials)
target_compile_features(minos_pinned_pack_test PRIVATE cxx_std_20)
set_target_properties(minos_pinned_pack_test PROPERTIES CXX_EXTENSIONS OFF)
if(AYTHER_CLANG_TIDY_COMMAND)
    set_target_properties(minos_pinned_pack_test PROPERTIES
        CXX_CLANG_TIDY "${AYTHER_CLANG_TIDY_COMMAND}")
endif()
if(MSVC)
    target_compile_options(minos_pinned_pack_test PRIVATE
        /W4 /WX /permissive- /EHsc)
else()
    target_compile_options(minos_pinned_pack_test PRIVATE
        -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME minos_pinned_pack COMMAND minos_pinned_pack_test)
set_tests_properties(minos_pinned_pack PROPERTIES
    LABELS "minos;unit" TIMEOUT 10)

add_executable(minos_pinned_game_materials_test
    pinned_game_materials_test.cpp)
target_link_libraries(minos_pinned_game_materials_test PRIVATE
    minos_materials)
target_compile_features(minos_pinned_game_materials_test PRIVATE cxx_std_20)
set_target_properties(minos_pinned_game_materials_test PROPERTIES
    CXX_EXTENSIONS OFF)
if(AYTHER_CLANG_TIDY_COMMAND)
    set_target_properties(minos_pinned_game_materials_test PROPERTIES
        CXX_CLANG_TIDY "${AYTHER_CLANG_TIDY_COMMAND}")
endif()
if(MSVC)
    target_compile_options(minos_pinned_game_materials_test PRIVATE
        /W4 /WX /permissive- /EHsc)
else()
    target_compile_options(minos_pinned_game_materials_test PRIVATE
        -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME minos_pinned_game_materials
    COMMAND minos_pinned_game_materials_test)
set_tests_properties(minos_pinned_game_materials PROPERTIES
    LABELS "minos;unit" TIMEOUT 10)

add_executable(minos_material_staging_budget_test
    material_staging_budget_test.cpp)
target_link_libraries(minos_material_staging_budget_test PRIVATE
    minos_materials)
target_compile_features(minos_material_staging_budget_test PRIVATE
    cxx_std_20)
set_target_properties(minos_material_staging_budget_test PROPERTIES
    CXX_EXTENSIONS OFF)
if(AYTHER_CLANG_TIDY_COMMAND)
    set_target_properties(minos_material_staging_budget_test PROPERTIES
        CXX_CLANG_TIDY "${AYTHER_CLANG_TIDY_COMMAND}")
endif()
if(MSVC)
    target_compile_options(minos_material_staging_budget_test PRIVATE
        /W4 /WX /permissive- /EHsc)
else()
    target_compile_options(minos_material_staging_budget_test PRIVATE
        -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME minos_material_staging_budget
    COMMAND minos_material_staging_budget_test)
set_tests_properties(minos_material_staging_budget PROPERTIES
    LABELS "minos;integration;limits" TIMEOUT 10)

add_executable(minos_isolated_saves_test
    isolated_saves_test.cpp
    "${CMAKE_CURRENT_SOURCE_DIR}/../../src/runtime_config.cpp")
target_include_directories(minos_isolated_saves_test PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/../../src")
target_link_libraries(minos_isolated_saves_test PRIVATE
    minos_preparation)
target_compile_features(minos_isolated_saves_test PRIVATE cxx_std_20)
set_target_properties(minos_isolated_saves_test PROPERTIES CXX_EXTENSIONS OFF)
if(AYTHER_CLANG_TIDY_COMMAND)
    set_target_properties(minos_isolated_saves_test PROPERTIES
        CXX_CLANG_TIDY "${AYTHER_CLANG_TIDY_COMMAND}")
endif()
if(MSVC)
    target_compile_options(minos_isolated_saves_test PRIVATE
        /W4 /WX /permissive- /EHsc)
else()
    target_compile_options(minos_isolated_saves_test PRIVATE
        -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME minos_isolated_saves COMMAND minos_isolated_saves_test)
set_tests_properties(minos_isolated_saves PROPERTIES
    LABELS "minos;integration" TIMEOUT 10)

add_executable(minos_ordinary_save_resume_test
    ordinary_save_resume_test.cpp
    "${CMAKE_CURRENT_SOURCE_DIR}/../../src/save_state_store.cpp")
target_include_directories(minos_ordinary_save_resume_test PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/../../src")
target_link_libraries(minos_ordinary_save_resume_test PRIVATE
    minos_preparation)
target_compile_features(minos_ordinary_save_resume_test PRIVATE cxx_std_20)
set_target_properties(minos_ordinary_save_resume_test PROPERTIES
    CXX_EXTENSIONS OFF)
if(AYTHER_CLANG_TIDY_COMMAND)
    set_target_properties(minos_ordinary_save_resume_test PROPERTIES
        CXX_CLANG_TIDY "${AYTHER_CLANG_TIDY_COMMAND}")
endif()
if(MSVC)
    target_compile_options(minos_ordinary_save_resume_test PRIVATE
        /W4 /WX /permissive- /EHsc)
else()
    target_compile_options(minos_ordinary_save_resume_test PRIVATE
        -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME minos_ordinary_save_resume
    COMMAND minos_ordinary_save_resume_test)
set_tests_properties(minos_ordinary_save_resume PROPERTIES
    LABELS "minos;integration" TIMEOUT 10)

add_executable(minos_isolated_runtime_data_test
    isolated_runtime_data_test.cpp
    "${CMAKE_CURRENT_SOURCE_DIR}/../../src/runtime_config.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/../../src/player_config.cpp")
target_include_directories(minos_isolated_runtime_data_test PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/../../src")
target_link_libraries(minos_isolated_runtime_data_test PRIVATE
    minos_preparation)
target_compile_features(minos_isolated_runtime_data_test PRIVATE cxx_std_20)
set_target_properties(minos_isolated_runtime_data_test PROPERTIES
    CXX_EXTENSIONS OFF)
if(AYTHER_CLANG_TIDY_COMMAND)
    set_target_properties(minos_isolated_runtime_data_test PROPERTIES
        CXX_CLANG_TIDY "${AYTHER_CLANG_TIDY_COMMAND}")
endif()
if(MSVC)
    target_compile_options(minos_isolated_runtime_data_test PRIVATE
        /W4 /WX /permissive- /EHsc)
else()
    target_compile_options(minos_isolated_runtime_data_test PRIVATE
        -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME minos_isolated_runtime_data
    COMMAND minos_isolated_runtime_data_test)
set_tests_properties(minos_isolated_runtime_data PROPERTIES
    LABELS "minos;integration" TIMEOUT 10)

add_executable(minos_material_consumption_guard_test
    material_consumption_guard_test.cpp)
target_link_libraries(minos_material_consumption_guard_test PRIVATE
    minos_domain)
target_compile_features(minos_material_consumption_guard_test PRIVATE
    cxx_std_20)
set_target_properties(minos_material_consumption_guard_test PROPERTIES
    CXX_EXTENSIONS OFF)
if(AYTHER_CLANG_TIDY_COMMAND)
    set_target_properties(minos_material_consumption_guard_test PROPERTIES
        CXX_CLANG_TIDY "${AYTHER_CLANG_TIDY_COMMAND}")
endif()
if(MSVC)
    target_compile_options(minos_material_consumption_guard_test PRIVATE
        /W4 /WX /permissive- /EHsc)
else()
    target_compile_options(minos_material_consumption_guard_test PRIVATE
        -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME minos_material_consumption_guard
    COMMAND minos_material_consumption_guard_test)
set_tests_properties(minos_material_consumption_guard PROPERTIES
    LABELS "minos;unit" TIMEOUT 10)

add_executable(minos_exclusive_evidence_directory_test
    exclusive_evidence_directory_test.cpp)
target_link_libraries(minos_exclusive_evidence_directory_test PRIVATE
    minos_evidence)
target_compile_features(minos_exclusive_evidence_directory_test PRIVATE
    cxx_std_20)
set_target_properties(minos_exclusive_evidence_directory_test PROPERTIES
    CXX_EXTENSIONS OFF)
if(AYTHER_CLANG_TIDY_COMMAND)
    set_target_properties(minos_exclusive_evidence_directory_test PROPERTIES
        CXX_CLANG_TIDY "${AYTHER_CLANG_TIDY_COMMAND}")
endif()
if(MSVC)
    target_compile_options(minos_exclusive_evidence_directory_test PRIVATE
        /W4 /WX /permissive- /EHsc)
else()
    target_compile_options(minos_exclusive_evidence_directory_test PRIVATE
        -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME minos_exclusive_evidence_directory
    COMMAND minos_exclusive_evidence_directory_test)
set_tests_properties(minos_exclusive_evidence_directory PROPERTIES
    LABELS "minos;integration" TIMEOUT 10)

add_executable(minos_reference_store_test reference_store_test.cpp)
target_link_libraries(minos_reference_store_test PRIVATE
    minos_evidence)
target_compile_features(minos_reference_store_test PRIVATE cxx_std_20)
set_target_properties(minos_reference_store_test PROPERTIES
    CXX_EXTENSIONS OFF)
if(AYTHER_CLANG_TIDY_COMMAND)
    set_target_properties(minos_reference_store_test PROPERTIES
        CXX_CLANG_TIDY "${AYTHER_CLANG_TIDY_COMMAND}")
endif()
if(MSVC)
    target_compile_options(minos_reference_store_test PRIVATE
        /W4 /WX /permissive- /EHsc)
else()
    target_compile_options(minos_reference_store_test PRIVATE
        -Wall -Wextra -Wpedantic -Werror)
endif()
if(WIN32)
    add_custom_command(TARGET minos_reference_store_test POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "$<IF:$<CONFIG:Debug>,${qa_toml_dll_debug},${qa_toml_dll_release}>"
            "$<TARGET_FILE_DIR:minos_reference_store_test>" VERBATIM)
endif()
add_test(NAME minos_reference_store COMMAND minos_reference_store_test)
set_tests_properties(minos_reference_store PROPERTIES
    LABELS "minos;integration" TIMEOUT 10)

add_executable(minos_fact_fragment_store_test
    fact_fragment_store_test.cpp)
target_link_libraries(minos_fact_fragment_store_test PRIVATE
    minos_evidence)
target_compile_features(minos_fact_fragment_store_test PRIVATE cxx_std_20)
set_target_properties(minos_fact_fragment_store_test PROPERTIES
    CXX_EXTENSIONS OFF)
if(AYTHER_CLANG_TIDY_COMMAND)
    set_target_properties(minos_fact_fragment_store_test PROPERTIES
        CXX_CLANG_TIDY "${AYTHER_CLANG_TIDY_COMMAND}")
endif()
if(MSVC)
    target_compile_options(minos_fact_fragment_store_test PRIVATE
        /W4 /WX /permissive- /EHsc)
else()
    target_compile_options(minos_fact_fragment_store_test PRIVATE
        -Wall -Wextra -Wpedantic -Werror)
endif()
if(WIN32)
    add_custom_command(TARGET minos_fact_fragment_store_test POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "$<IF:$<CONFIG:Debug>,${qa_toml_dll_debug},${qa_toml_dll_release}>"
            "$<TARGET_FILE_DIR:minos_fact_fragment_store_test>" VERBATIM)
endif()
add_test(NAME minos_fact_fragment_store
    COMMAND minos_fact_fragment_store_test)
set_tests_properties(minos_fact_fragment_store PROPERTIES
    LABELS "minos;integration" TIMEOUT 10)

add_executable(minos_fact_integrity_test fact_integrity_test.cpp)
target_link_libraries(minos_fact_integrity_test PRIVATE
    minos_evidence)
target_compile_features(minos_fact_integrity_test PRIVATE cxx_std_20)
set_target_properties(minos_fact_integrity_test PROPERTIES
    CXX_EXTENSIONS OFF)
if(AYTHER_CLANG_TIDY_COMMAND)
    set_target_properties(minos_fact_integrity_test PROPERTIES
        CXX_CLANG_TIDY "${AYTHER_CLANG_TIDY_COMMAND}")
endif()
if(MSVC)
    target_compile_options(minos_fact_integrity_test PRIVATE
        /W4 /WX /permissive- /EHsc)
else()
    target_compile_options(minos_fact_integrity_test PRIVATE
        -Wall -Wextra -Wpedantic -Werror)
endif()
if(WIN32)
    add_custom_command(TARGET minos_fact_integrity_test POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "$<IF:$<CONFIG:Debug>,${qa_toml_dll_debug},${qa_toml_dll_release}>"
            "$<TARGET_FILE_DIR:minos_fact_integrity_test>" VERBATIM)
endif()
add_test(NAME minos_fact_integrity COMMAND minos_fact_integrity_test)
set_tests_properties(minos_fact_integrity PROPERTIES
    LABELS "minos;integration;integrity" TIMEOUT 10)

add_executable(minos_fact_relationship_test fact_relationship_test.cpp)
target_link_libraries(minos_fact_relationship_test PRIVATE
    minos_evidence)
target_compile_features(minos_fact_relationship_test PRIVATE cxx_std_20)
set_target_properties(minos_fact_relationship_test PROPERTIES
    CXX_EXTENSIONS OFF)
if(AYTHER_CLANG_TIDY_COMMAND)
    set_target_properties(minos_fact_relationship_test PROPERTIES
        CXX_CLANG_TIDY "${AYTHER_CLANG_TIDY_COMMAND}")
endif()
if(MSVC)
    target_compile_options(minos_fact_relationship_test PRIVATE
        /W4 /WX /permissive- /EHsc)
else()
    target_compile_options(minos_fact_relationship_test PRIVATE
        -Wall -Wextra -Wpedantic -Werror)
endif()
if(WIN32)
    add_custom_command(TARGET minos_fact_relationship_test POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "$<IF:$<CONFIG:Debug>,${qa_toml_dll_debug},${qa_toml_dll_release}>"
            "$<TARGET_FILE_DIR:minos_fact_relationship_test>" VERBATIM)
endif()
add_test(NAME minos_fact_relationship COMMAND minos_fact_relationship_test)
set_tests_properties(minos_fact_relationship PROPERTIES
    LABELS "minos;integration;integrity" TIMEOUT 10)

add_executable(minos_fact_shared_order_test fact_shared_order_test.cpp)
target_link_libraries(minos_fact_shared_order_test PRIVATE
    minos_evidence)
target_compile_features(minos_fact_shared_order_test PRIVATE cxx_std_20)
set_target_properties(minos_fact_shared_order_test PROPERTIES
    CXX_EXTENSIONS OFF)
if(AYTHER_CLANG_TIDY_COMMAND)
    set_target_properties(minos_fact_shared_order_test PROPERTIES
        CXX_CLANG_TIDY "${AYTHER_CLANG_TIDY_COMMAND}")
endif()
if(MSVC)
    target_compile_options(minos_fact_shared_order_test PRIVATE
        /W4 /WX /permissive- /EHsc)
else()
    target_compile_options(minos_fact_shared_order_test PRIVATE
        -Wall -Wextra -Wpedantic -Werror)
endif()
if(WIN32)
    add_custom_command(TARGET minos_fact_shared_order_test POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "$<IF:$<CONFIG:Debug>,${qa_toml_dll_debug},${qa_toml_dll_release}>"
            "$<TARGET_FILE_DIR:minos_fact_shared_order_test>" VERBATIM)
endif()
add_test(NAME minos_fact_shared_order COMMAND minos_fact_shared_order_test)
set_tests_properties(minos_fact_shared_order PROPERTIES
    LABELS "minos;integration;integrity" TIMEOUT 10)

add_executable(minos_pcm_block_store_test pcm_block_store_test.cpp)
target_link_libraries(minos_pcm_block_store_test PRIVATE
    minos_evidence)
target_compile_features(minos_pcm_block_store_test PRIVATE cxx_std_20)
set_target_properties(minos_pcm_block_store_test PROPERTIES
    CXX_EXTENSIONS OFF)
if(AYTHER_CLANG_TIDY_COMMAND)
    set_target_properties(minos_pcm_block_store_test PROPERTIES
        CXX_CLANG_TIDY "${AYTHER_CLANG_TIDY_COMMAND}")
endif()
if(MSVC)
    target_compile_options(minos_pcm_block_store_test PRIVATE
        /W4 /WX /permissive- /EHsc)
else()
    target_compile_options(minos_pcm_block_store_test PRIVATE
        -Wall -Wextra -Wpedantic -Werror)
endif()
if(WIN32)
    add_custom_command(TARGET minos_pcm_block_store_test POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "$<IF:$<CONFIG:Debug>,${qa_toml_dll_debug},${qa_toml_dll_release}>"
            "$<TARGET_FILE_DIR:minos_pcm_block_store_test>" VERBATIM)
endif()
add_test(NAME minos_pcm_block_store COMMAND minos_pcm_block_store_test)
set_tests_properties(minos_pcm_block_store PROPERTIES
    LABELS "minos;integration" TIMEOUT 10)

add_executable(minos_audio_integrity_test audio_integrity_test.cpp)
target_link_libraries(minos_audio_integrity_test PRIVATE
    minos_evidence)
target_compile_features(minos_audio_integrity_test PRIVATE cxx_std_20)
set_target_properties(minos_audio_integrity_test PROPERTIES
    CXX_EXTENSIONS OFF)
if(AYTHER_CLANG_TIDY_COMMAND)
    set_target_properties(minos_audio_integrity_test PROPERTIES
        CXX_CLANG_TIDY "${AYTHER_CLANG_TIDY_COMMAND}")
endif()
if(MSVC)
    target_compile_options(minos_audio_integrity_test PRIVATE
        /W4 /WX /permissive- /EHsc)
else()
    target_compile_options(minos_audio_integrity_test PRIVATE
        -Wall -Wextra -Wpedantic -Werror)
endif()
if(WIN32)
    add_custom_command(TARGET minos_audio_integrity_test POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "$<IF:$<CONFIG:Debug>,${qa_toml_dll_debug},${qa_toml_dll_release}>"
            "$<TARGET_FILE_DIR:minos_audio_integrity_test>" VERBATIM)
endif()
add_test(NAME minos_audio_integrity COMMAND minos_audio_integrity_test)
set_tests_properties(minos_audio_integrity PROPERTIES
    LABELS "minos;integration;integrity" TIMEOUT 10)

add_executable(minos_durable_file_test durable_file_test.cpp)
target_link_libraries(minos_durable_file_test PRIVATE
    minos_evidence)
target_compile_features(minos_durable_file_test PRIVATE cxx_std_20)
set_target_properties(minos_durable_file_test PROPERTIES CXX_EXTENSIONS OFF)
if(AYTHER_CLANG_TIDY_COMMAND)
    set_target_properties(minos_durable_file_test PROPERTIES
        CXX_CLANG_TIDY "${AYTHER_CLANG_TIDY_COMMAND}")
endif()
if(MSVC)
    target_compile_options(minos_durable_file_test PRIVATE
        /W4 /WX /permissive- /EHsc)
else()
    target_compile_options(minos_durable_file_test PRIVATE
        -Wall -Wextra -Wpedantic -Werror)
endif()
if(WIN32)
    add_custom_command(TARGET minos_durable_file_test POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "$<IF:$<CONFIG:Debug>,${qa_toml_dll_debug},${qa_toml_dll_release}>"
            "$<TARGET_FILE_DIR:minos_durable_file_test>" VERBATIM)
endif()
add_test(NAME minos_durable_file COMMAND minos_durable_file_test)
set_tests_properties(minos_durable_file PROPERTIES
    LABELS "minos;integration" TIMEOUT 10)

add_executable(minos_checkpoint_store_test checkpoint_store_test.cpp)
target_link_libraries(minos_checkpoint_store_test PRIVATE
    minos_evidence)
target_compile_features(minos_checkpoint_store_test PRIVATE cxx_std_20)
set_target_properties(minos_checkpoint_store_test PROPERTIES
    CXX_EXTENSIONS OFF)
if(AYTHER_CLANG_TIDY_COMMAND)
    set_target_properties(minos_checkpoint_store_test PROPERTIES
        CXX_CLANG_TIDY "${AYTHER_CLANG_TIDY_COMMAND}")
endif()
if(MSVC)
    target_compile_options(minos_checkpoint_store_test PRIVATE
        /W4 /WX /permissive- /EHsc)
else()
    target_compile_options(minos_checkpoint_store_test PRIVATE
        -Wall -Wextra -Wpedantic -Werror)
endif()
if(WIN32)
    add_custom_command(TARGET minos_checkpoint_store_test POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "$<IF:$<CONFIG:Debug>,${qa_toml_dll_debug},${qa_toml_dll_release}>"
            "$<TARGET_FILE_DIR:minos_checkpoint_store_test>" VERBATIM)
endif()
add_test(NAME minos_checkpoint_store COMMAND minos_checkpoint_store_test)
set_tests_properties(minos_checkpoint_store PROPERTIES
    LABELS "minos;integration" TIMEOUT 10)

add_executable(minos_checkpoint_threshold_test checkpoint_threshold_test.cpp)
target_link_libraries(minos_checkpoint_threshold_test PRIVATE
    minos_evidence)
target_compile_features(minos_checkpoint_threshold_test PRIVATE cxx_std_20)
set_target_properties(minos_checkpoint_threshold_test PROPERTIES
    CXX_EXTENSIONS OFF)
if(AYTHER_CLANG_TIDY_COMMAND)
    set_target_properties(minos_checkpoint_threshold_test PROPERTIES
        CXX_CLANG_TIDY "${AYTHER_CLANG_TIDY_COMMAND}")
endif()
if(MSVC)
    target_compile_options(minos_checkpoint_threshold_test PRIVATE
        /W4 /WX /permissive- /EHsc)
else()
    target_compile_options(minos_checkpoint_threshold_test PRIVATE
        -Wall -Wextra -Wpedantic -Werror)
endif()
if(WIN32)
    add_custom_command(TARGET minos_checkpoint_threshold_test POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "$<IF:$<CONFIG:Debug>,${qa_toml_dll_debug},${qa_toml_dll_release}>"
            "$<TARGET_FILE_DIR:minos_checkpoint_threshold_test>" VERBATIM)
endif()
add_test(NAME minos_checkpoint_threshold
    COMMAND minos_checkpoint_threshold_test)
set_tests_properties(minos_checkpoint_threshold PROPERTIES
    LABELS "minos;integration" TIMEOUT 10)

add_executable(minos_request_ledger_test request_ledger_test.cpp)
target_link_libraries(minos_request_ledger_test PRIVATE
    minos_evidence)
target_compile_features(minos_request_ledger_test PRIVATE cxx_std_20)
set_target_properties(minos_request_ledger_test PROPERTIES
    CXX_EXTENSIONS OFF)
if(AYTHER_CLANG_TIDY_COMMAND)
    set_target_properties(minos_request_ledger_test PROPERTIES
        CXX_CLANG_TIDY "${AYTHER_CLANG_TIDY_COMMAND}")
endif()
if(MSVC)
    target_compile_options(minos_request_ledger_test PRIVATE
        /W4 /WX /permissive- /EHsc)
else()
    target_compile_options(minos_request_ledger_test PRIVATE
        -Wall -Wextra -Wpedantic -Werror)
endif()
if(WIN32)
    add_custom_command(TARGET minos_request_ledger_test POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "$<IF:$<CONFIG:Debug>,${qa_toml_dll_debug},${qa_toml_dll_release}>"
            "$<TARGET_FILE_DIR:minos_request_ledger_test>" VERBATIM)
endif()
add_test(NAME minos_request_ledger COMMAND minos_request_ledger_test)
set_tests_properties(minos_request_ledger PROPERTIES
    LABELS "minos;integration" TIMEOUT 10)

add_executable(minos_run_recovery_test run_recovery_test.cpp)
target_link_libraries(minos_run_recovery_test PRIVATE
    minos_evidence)
target_compile_features(minos_run_recovery_test PRIVATE cxx_std_20)
set_target_properties(minos_run_recovery_test PROPERTIES CXX_EXTENSIONS OFF)
if(AYTHER_CLANG_TIDY_COMMAND)
    set_target_properties(minos_run_recovery_test PROPERTIES
        CXX_CLANG_TIDY "${AYTHER_CLANG_TIDY_COMMAND}")
endif()
if(MSVC)
    target_compile_options(minos_run_recovery_test PRIVATE
        /W4 /WX /permissive- /EHsc)
else()
    target_compile_options(minos_run_recovery_test PRIVATE
        -Wall -Wextra -Wpedantic -Werror)
endif()
if(WIN32)
    add_custom_command(TARGET minos_run_recovery_test POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "$<IF:$<CONFIG:Debug>,${qa_toml_dll_debug},${qa_toml_dll_release}>"
            "$<TARGET_FILE_DIR:minos_run_recovery_test>" VERBATIM)
endif()
add_test(NAME minos_run_recovery COMMAND minos_run_recovery_test)
set_tests_properties(minos_run_recovery PROPERTIES
    LABELS "minos;integration" TIMEOUT 10)

add_executable(minos_checkpoint_artifact_audit_test
    checkpoint_artifact_audit_test.cpp)
target_link_libraries(minos_checkpoint_artifact_audit_test PRIVATE
    minos_evidence)
target_compile_features(minos_checkpoint_artifact_audit_test PRIVATE
    cxx_std_20)
set_target_properties(minos_checkpoint_artifact_audit_test PROPERTIES
    CXX_EXTENSIONS OFF)
if(AYTHER_CLANG_TIDY_COMMAND)
    set_target_properties(minos_checkpoint_artifact_audit_test PROPERTIES
        CXX_CLANG_TIDY "${AYTHER_CLANG_TIDY_COMMAND}")
endif()
if(MSVC)
    target_compile_options(minos_checkpoint_artifact_audit_test PRIVATE
        /W4 /WX /permissive- /EHsc)
else()
    target_compile_options(minos_checkpoint_artifact_audit_test PRIVATE
        -Wall -Wextra -Wpedantic -Werror)
endif()
if(WIN32)
    add_custom_command(TARGET minos_checkpoint_artifact_audit_test POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "$<IF:$<CONFIG:Debug>,${qa_toml_dll_debug},${qa_toml_dll_release}>"
            "$<TARGET_FILE_DIR:minos_checkpoint_artifact_audit_test>"
        VERBATIM)
endif()
add_test(NAME minos_checkpoint_artifact_audit
    COMMAND minos_checkpoint_artifact_audit_test)
set_tests_properties(minos_checkpoint_artifact_audit PROPERTIES
    LABELS "minos;integration" TIMEOUT 10)

add_executable(minos_evidence_schema_compatibility_test
    evidence_schema_compatibility_test.cpp)
target_link_libraries(minos_evidence_schema_compatibility_test PRIVATE
    minos_evidence)
target_compile_features(minos_evidence_schema_compatibility_test PRIVATE
    cxx_std_20)
set_target_properties(minos_evidence_schema_compatibility_test PROPERTIES
    CXX_EXTENSIONS OFF)
if(AYTHER_CLANG_TIDY_COMMAND)
    set_target_properties(minos_evidence_schema_compatibility_test PROPERTIES
        CXX_CLANG_TIDY "${AYTHER_CLANG_TIDY_COMMAND}")
endif()
if(MSVC)
    target_compile_options(minos_evidence_schema_compatibility_test PRIVATE
        /W4 /WX /permissive- /EHsc)
else()
    target_compile_options(minos_evidence_schema_compatibility_test PRIVATE
        -Wall -Wextra -Wpedantic -Werror)
endif()
if(WIN32)
    add_custom_command(TARGET minos_evidence_schema_compatibility_test
        POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "$<IF:$<CONFIG:Debug>,${qa_toml_dll_debug},${qa_toml_dll_release}>"
            "$<TARGET_FILE_DIR:minos_evidence_schema_compatibility_test>"
        VERBATIM)
endif()
add_test(NAME minos_evidence_schema_compatibility
    COMMAND minos_evidence_schema_compatibility_test)
set_tests_properties(minos_evidence_schema_compatibility PROPERTIES
    LABELS "minos;integration;contract" TIMEOUT 10)

add_executable(minos_wav_derivation_test wav_derivation_test.cpp)
target_link_libraries(minos_wav_derivation_test PRIVATE
    minos_evidence)
target_compile_features(minos_wav_derivation_test PRIVATE cxx_std_20)
set_target_properties(minos_wav_derivation_test PROPERTIES
    CXX_EXTENSIONS OFF)
if(AYTHER_CLANG_TIDY_COMMAND)
    set_target_properties(minos_wav_derivation_test PROPERTIES
        CXX_CLANG_TIDY "${AYTHER_CLANG_TIDY_COMMAND}")
endif()
if(MSVC)
    target_compile_options(minos_wav_derivation_test PRIVATE
        /W4 /WX /permissive- /EHsc)
else()
    target_compile_options(minos_wav_derivation_test PRIVATE
        -Wall -Wextra -Wpedantic -Werror)
endif()
if(WIN32)
    add_custom_command(TARGET minos_wav_derivation_test POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "$<IF:$<CONFIG:Debug>,${qa_toml_dll_debug},${qa_toml_dll_release}>"
            "$<TARGET_FILE_DIR:minos_wav_derivation_test>" VERBATIM)
endif()
add_test(NAME minos_wav_derivation COMMAND minos_wav_derivation_test)
set_tests_properties(minos_wav_derivation PROPERTIES
    LABELS "minos;integration" TIMEOUT 10)

add_executable(minos_disk_full_publication_test
    disk_full_publication_test.cpp)
target_link_libraries(minos_disk_full_publication_test PRIVATE
    minos_evidence)
target_compile_features(minos_disk_full_publication_test PRIVATE cxx_std_20)
set_target_properties(minos_disk_full_publication_test PROPERTIES
    CXX_EXTENSIONS OFF)
if(AYTHER_CLANG_TIDY_COMMAND)
    set_target_properties(minos_disk_full_publication_test PROPERTIES
        CXX_CLANG_TIDY "${AYTHER_CLANG_TIDY_COMMAND}")
endif()
if(MSVC)
    target_compile_options(minos_disk_full_publication_test PRIVATE
        /W4 /WX /permissive- /EHsc)
else()
    target_compile_options(minos_disk_full_publication_test PRIVATE
        -Wall -Wextra -Wpedantic -Werror)
endif()
if(WIN32)
    add_custom_command(TARGET minos_disk_full_publication_test POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "$<IF:$<CONFIG:Debug>,${qa_toml_dll_debug},${qa_toml_dll_release}>"
            "$<TARGET_FILE_DIR:minos_disk_full_publication_test>" VERBATIM)
endif()
add_test(NAME minos_disk_full_publication
    COMMAND minos_disk_full_publication_test)
set_tests_properties(minos_disk_full_publication PROPERTIES
    LABELS "minos;integration;fault" TIMEOUT 10)

add_executable(minos_durable_boundary_test durable_boundary_test.cpp)
target_link_libraries(minos_durable_boundary_test PRIVATE
    minos_evidence)
target_compile_features(minos_durable_boundary_test PRIVATE cxx_std_20)
set_target_properties(minos_durable_boundary_test PROPERTIES
    CXX_EXTENSIONS OFF)
if(AYTHER_CLANG_TIDY_COMMAND)
    set_target_properties(minos_durable_boundary_test PROPERTIES
        CXX_CLANG_TIDY "${AYTHER_CLANG_TIDY_COMMAND}")
endif()
if(MSVC)
    target_compile_options(minos_durable_boundary_test PRIVATE
        /W4 /WX /permissive- /EHsc)
else()
    target_compile_options(minos_durable_boundary_test PRIVATE
        -Wall -Wextra -Wpedantic -Werror)
endif()
if(WIN32)
    add_custom_command(TARGET minos_durable_boundary_test POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "$<IF:$<CONFIG:Debug>,${qa_toml_dll_debug},${qa_toml_dll_release}>"
            "$<TARGET_FILE_DIR:minos_durable_boundary_test>" VERBATIM)
endif()
add_test(NAME minos_durable_boundary COMMAND minos_durable_boundary_test)
set_tests_properties(minos_durable_boundary PROPERTIES
    LABELS "minos;integration;fault" TIMEOUT 10)

add_executable(minos_play_launch_manifest_test
    play_launch_manifest_test.cpp)
target_link_libraries(minos_play_launch_manifest_test PRIVATE
    minos_model_toml)
target_compile_features(minos_play_launch_manifest_test PRIVATE cxx_std_20)
set_target_properties(minos_play_launch_manifest_test PROPERTIES
    CXX_EXTENSIONS OFF)
if(AYTHER_CLANG_TIDY_COMMAND)
    set_target_properties(minos_play_launch_manifest_test PROPERTIES
        CXX_CLANG_TIDY "${AYTHER_CLANG_TIDY_COMMAND}")
endif()
if(MSVC)
    target_compile_options(minos_play_launch_manifest_test PRIVATE
        /W4 /WX /permissive- /EHsc)
else()
    target_compile_options(minos_play_launch_manifest_test PRIVATE
        -Wall -Wextra -Wpedantic -Werror)
endif()
if(WIN32)
    add_custom_command(TARGET minos_play_launch_manifest_test POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "$<IF:$<CONFIG:Debug>,${qa_toml_dll_debug},${qa_toml_dll_release}>"
            "$<TARGET_FILE_DIR:minos_play_launch_manifest_test>" VERBATIM)
endif()
add_test(NAME minos_play_launch_manifest
    COMMAND minos_play_launch_manifest_test)
set_tests_properties(minos_play_launch_manifest PROPERTIES
    LABELS "minos;unit" TIMEOUT 10)

add_executable(minos_protocol_header_test protocol_header_test.cpp)
target_link_libraries(minos_protocol_header_test PRIVATE minos_domain)
target_compile_features(minos_protocol_header_test PRIVATE cxx_std_20)
set_target_properties(minos_protocol_header_test PROPERTIES CXX_EXTENSIONS OFF)
if(MSVC)
    target_compile_options(minos_protocol_header_test PRIVATE
        /W4 /WX /permissive- /EHsc)
else()
    target_compile_options(minos_protocol_header_test PRIVATE
        -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME minos_protocol_header COMMAND minos_protocol_header_test)
set_tests_properties(minos_protocol_header PROPERTIES
    LABELS "minos;contract" TIMEOUT 10)

add_executable(minos_recording_header_test recording_header_test.cpp)
target_link_libraries(minos_recording_header_test PRIVATE
    minos_domain)
target_compile_features(minos_recording_header_test PRIVATE cxx_std_20)
set_target_properties(minos_recording_header_test PROPERTIES
    CXX_EXTENSIONS OFF)
if(AYTHER_CLANG_TIDY_COMMAND)
    set_target_properties(minos_recording_header_test PROPERTIES
        CXX_CLANG_TIDY "${AYTHER_CLANG_TIDY_COMMAND}")
endif()
if(MSVC)
    target_compile_options(minos_recording_header_test PRIVATE
        /W4 /WX /permissive- /EHsc)
else()
    target_compile_options(minos_recording_header_test PRIVATE
        -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME minos_recording_header COMMAND minos_recording_header_test)
set_tests_properties(minos_recording_header PROPERTIES
    LABELS "minos;contract" TIMEOUT 10)

add_executable(minos_recording_layout_test recording_layout_test.cpp)
target_link_libraries(minos_recording_layout_test PRIVATE
    minos_domain)
target_compile_features(minos_recording_layout_test PRIVATE cxx_std_20)
set_target_properties(minos_recording_layout_test PROPERTIES
    CXX_EXTENSIONS OFF)
if(AYTHER_CLANG_TIDY_COMMAND)
    set_target_properties(minos_recording_layout_test PROPERTIES
        CXX_CLANG_TIDY "${AYTHER_CLANG_TIDY_COMMAND}")
endif()
if(MSVC)
    target_compile_options(minos_recording_layout_test PRIVATE
        /W4 /WX /permissive- /EHsc)
else()
    target_compile_options(minos_recording_layout_test PRIVATE
        -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME minos_recording_layout COMMAND minos_recording_layout_test)
set_tests_properties(minos_recording_layout PROPERTIES
    LABELS "minos;contract" TIMEOUT 10)

add_executable(minos_recording_input_source_test
    recording_input_source_test.cpp)
target_link_libraries(minos_recording_input_source_test PRIVATE
    minos_domain)
target_compile_features(minos_recording_input_source_test PRIVATE cxx_std_20)
set_target_properties(minos_recording_input_source_test PROPERTIES
    CXX_EXTENSIONS OFF)
if(AYTHER_CLANG_TIDY_COMMAND)
    set_target_properties(minos_recording_input_source_test PROPERTIES
        CXX_CLANG_TIDY "${AYTHER_CLANG_TIDY_COMMAND}")
endif()
if(MSVC)
    target_compile_options(minos_recording_input_source_test PRIVATE
        /W4 /WX /permissive- /EHsc)
else()
    target_compile_options(minos_recording_input_source_test PRIVATE
        -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME minos_recording_input_source
    COMMAND minos_recording_input_source_test)
set_tests_properties(minos_recording_input_source PROPERTIES
    LABELS "minos;contract" TIMEOUT 10)

add_executable(minos_recording_replay_preparation_test
    recording_replay_preparation_test.cpp)
target_link_libraries(minos_recording_replay_preparation_test PRIVATE
    minos_domain zstd::libzstd)
target_compile_features(minos_recording_replay_preparation_test PRIVATE
    cxx_std_20)
set_target_properties(minos_recording_replay_preparation_test PROPERTIES
    CXX_EXTENSIONS OFF)
if(AYTHER_CLANG_TIDY_COMMAND)
    set_target_properties(minos_recording_replay_preparation_test PROPERTIES
        CXX_CLANG_TIDY "${AYTHER_CLANG_TIDY_COMMAND}")
endif()
if(MSVC)
    target_compile_options(minos_recording_replay_preparation_test PRIVATE
        /W4 /WX /permissive- /EHsc)
else()
    target_compile_options(minos_recording_replay_preparation_test PRIVATE
        -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME minos_recording_replay_preparation
    COMMAND minos_recording_replay_preparation_test)
set_tests_properties(minos_recording_replay_preparation PROPERTIES
    LABELS "minos;contract" TIMEOUT 10)

add_executable(minos_recording_size_limits_test
    recording_size_limits_test.cpp)
target_link_libraries(minos_recording_size_limits_test PRIVATE
    minos_domain zstd::libzstd)
target_compile_features(minos_recording_size_limits_test PRIVATE cxx_std_20)
set_target_properties(minos_recording_size_limits_test PROPERTIES
    CXX_EXTENSIONS OFF)
if(AYTHER_CLANG_TIDY_COMMAND)
    set_target_properties(minos_recording_size_limits_test PROPERTIES
        CXX_CLANG_TIDY "${AYTHER_CLANG_TIDY_COMMAND}")
endif()
if(MSVC)
    target_compile_options(minos_recording_size_limits_test PRIVATE
        /W4 /WX /permissive- /EHsc)
else()
    target_compile_options(minos_recording_size_limits_test PRIVATE
        -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME minos_recording_size_limits
    COMMAND minos_recording_size_limits_test)
set_tests_properties(minos_recording_size_limits PROPERTIES
    LABELS "minos;contract;limits" TIMEOUT 30)

add_executable(minos_replay_duration_limit_test
    replay_duration_limit_test.cpp)
target_link_libraries(minos_replay_duration_limit_test PRIVATE
    minos_domain)
target_compile_features(minos_replay_duration_limit_test PRIVATE cxx_std_20)
set_target_properties(minos_replay_duration_limit_test PROPERTIES
    CXX_EXTENSIONS OFF)
if(AYTHER_CLANG_TIDY_COMMAND)
    set_target_properties(minos_replay_duration_limit_test PROPERTIES
        CXX_CLANG_TIDY "${AYTHER_CLANG_TIDY_COMMAND}")
endif()
if(MSVC)
    target_compile_options(minos_replay_duration_limit_test PRIVATE
        /W4 /WX /permissive- /EHsc)
else()
    target_compile_options(minos_replay_duration_limit_test PRIVATE
        -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME minos_replay_duration_limit
    COMMAND minos_replay_duration_limit_test)
set_tests_properties(minos_replay_duration_limit PROPERTIES
    LABELS "minos;unit;limits" TIMEOUT 10)

add_executable(minos_replay_start_policy_test replay_start_policy_test.cpp)
target_link_libraries(minos_replay_start_policy_test PRIVATE
    minos_domain)
target_compile_features(minos_replay_start_policy_test PRIVATE cxx_std_20)
set_target_properties(minos_replay_start_policy_test PROPERTIES
    CXX_EXTENSIONS OFF)
if(AYTHER_CLANG_TIDY_COMMAND)
    set_target_properties(minos_replay_start_policy_test PROPERTIES
        CXX_CLANG_TIDY "${AYTHER_CLANG_TIDY_COMMAND}")
endif()
if(MSVC)
    target_compile_options(minos_replay_start_policy_test PRIVATE
        /W4 /WX /permissive- /EHsc)
else()
    target_compile_options(minos_replay_start_policy_test PRIVATE
        -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME minos_replay_start_policy
    COMMAND minos_replay_start_policy_test)
set_tests_properties(minos_replay_start_policy PROPERTIES
    LABELS "minos;contract" TIMEOUT 10)

add_executable(minos_hd_initialization_test hd_initialization_test.cpp)
target_link_libraries(minos_hd_initialization_test PRIVATE
    minos_domain)
target_compile_features(minos_hd_initialization_test PRIVATE cxx_std_20)
set_target_properties(minos_hd_initialization_test PROPERTIES
    CXX_EXTENSIONS OFF)
if(AYTHER_CLANG_TIDY_COMMAND)
    set_target_properties(minos_hd_initialization_test PROPERTIES
        CXX_CLANG_TIDY "${AYTHER_CLANG_TIDY_COMMAND}")
endif()
if(MSVC)
    target_compile_options(minos_hd_initialization_test PRIVATE
        /W4 /WX /permissive- /EHsc)
else()
    target_compile_options(minos_hd_initialization_test PRIVATE
        -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME minos_hd_initialization
    COMMAND minos_hd_initialization_test)
set_tests_properties(minos_hd_initialization PROPERTIES
    LABELS "minos;contract" TIMEOUT 10)

add_executable(minos_initial_state_publication_test
    initial_state_publication_test.cpp)
target_link_libraries(minos_initial_state_publication_test PRIVATE
    minos_domain)
target_compile_features(minos_initial_state_publication_test PRIVATE
    cxx_std_20)
set_target_properties(minos_initial_state_publication_test PROPERTIES
    CXX_EXTENSIONS OFF)
if(AYTHER_CLANG_TIDY_COMMAND)
    set_target_properties(minos_initial_state_publication_test PROPERTIES
        CXX_CLANG_TIDY "${AYTHER_CLANG_TIDY_COMMAND}")
endif()
if(MSVC)
    target_compile_options(minos_initial_state_publication_test PRIVATE
        /W4 /WX /permissive- /EHsc)
else()
    target_compile_options(minos_initial_state_publication_test PRIVATE
        -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME minos_initial_state_publication
    COMMAND minos_initial_state_publication_test)
set_tests_properties(minos_initial_state_publication PROPERTIES
    LABELS "minos;contract" TIMEOUT 10)

add_executable(minos_recording_replay_loop_test
    recording_replay_loop_test.cpp)
target_link_libraries(minos_recording_replay_loop_test PRIVATE
    minos_domain)
target_compile_features(minos_recording_replay_loop_test PRIVATE cxx_std_20)
set_target_properties(minos_recording_replay_loop_test PROPERTIES
    CXX_EXTENSIONS OFF)
if(AYTHER_CLANG_TIDY_COMMAND)
    set_target_properties(minos_recording_replay_loop_test PROPERTIES
        CXX_CLANG_TIDY "${AYTHER_CLANG_TIDY_COMMAND}")
endif()
if(MSVC)
    target_compile_options(minos_recording_replay_loop_test PRIVATE
        /W4 /WX /permissive- /EHsc)
else()
    target_compile_options(minos_recording_replay_loop_test PRIVATE
        -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME minos_recording_replay_loop
    COMMAND minos_recording_replay_loop_test)
set_tests_properties(minos_recording_replay_loop PROPERTIES
    LABELS "minos;contract" TIMEOUT 10)

add_executable(minos_replay_control_gate_test
    replay_control_gate_test.cpp)
target_link_libraries(minos_replay_control_gate_test PRIVATE
    minos_domain)
target_compile_features(minos_replay_control_gate_test PRIVATE cxx_std_20)
set_target_properties(minos_replay_control_gate_test PROPERTIES
    CXX_EXTENSIONS OFF)
if(AYTHER_CLANG_TIDY_COMMAND)
    set_target_properties(minos_replay_control_gate_test PROPERTIES
        CXX_CLANG_TIDY "${AYTHER_CLANG_TIDY_COMMAND}")
endif()
if(MSVC)
    target_compile_options(minos_replay_control_gate_test PRIVATE
        /W4 /WX /permissive- /EHsc)
else()
    target_compile_options(minos_replay_control_gate_test PRIVATE
        -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME minos_replay_control_gate
    COMMAND minos_replay_control_gate_test)
set_tests_properties(minos_replay_control_gate PROPERTIES
    LABELS "minos;contract" TIMEOUT 10)

add_executable(minos_replay_condition_lock_test
    replay_condition_lock_test.cpp)
target_link_libraries(minos_replay_condition_lock_test PRIVATE
    minos_domain)
target_compile_features(minos_replay_condition_lock_test PRIVATE cxx_std_20)
set_target_properties(minos_replay_condition_lock_test PROPERTIES
    CXX_EXTENSIONS OFF)
if(AYTHER_CLANG_TIDY_COMMAND)
    set_target_properties(minos_replay_condition_lock_test PROPERTIES
        CXX_CLANG_TIDY "${AYTHER_CLANG_TIDY_COMMAND}")
endif()
if(MSVC)
    target_compile_options(minos_replay_condition_lock_test PRIVATE
        /W4 /WX /permissive- /EHsc)
else()
    target_compile_options(minos_replay_condition_lock_test PRIVATE
        -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME minos_replay_condition_lock
    COMMAND minos_replay_condition_lock_test)
set_tests_properties(minos_replay_condition_lock PROPERTIES
    LABELS "minos;contract" TIMEOUT 10)

add_executable(minos_replay_progress_test replay_progress_test.cpp)
target_link_libraries(minos_replay_progress_test PRIVATE
    minos_domain)
target_compile_features(minos_replay_progress_test PRIVATE cxx_std_20)
set_target_properties(minos_replay_progress_test PROPERTIES
    CXX_EXTENSIONS OFF)
if(AYTHER_CLANG_TIDY_COMMAND)
    set_target_properties(minos_replay_progress_test PROPERTIES
        CXX_CLANG_TIDY "${AYTHER_CLANG_TIDY_COMMAND}")
endif()
if(MSVC)
    target_compile_options(minos_replay_progress_test PRIVATE
        /W4 /WX /permissive- /EHsc)
else()
    target_compile_options(minos_replay_progress_test PRIVATE
        -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME minos_replay_progress COMMAND minos_replay_progress_test)
set_tests_properties(minos_replay_progress PROPERTIES
    LABELS "minos;contract" TIMEOUT 10)

add_executable(minos_replay_production_close_test
    replay_production_close_test.cpp)
target_link_libraries(minos_replay_production_close_test PRIVATE
    minos_domain)
target_compile_features(minos_replay_production_close_test PRIVATE cxx_std_20)
set_target_properties(minos_replay_production_close_test PROPERTIES
    CXX_EXTENSIONS OFF)
if(AYTHER_CLANG_TIDY_COMMAND)
    set_target_properties(minos_replay_production_close_test PROPERTIES
        CXX_CLANG_TIDY "${AYTHER_CLANG_TIDY_COMMAND}")
endif()
if(MSVC)
    target_compile_options(minos_replay_production_close_test PRIVATE
        /W4 /WX /permissive- /EHsc)
else()
    target_compile_options(minos_replay_production_close_test PRIVATE
        -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME minos_replay_production_close
    COMMAND minos_replay_production_close_test)
set_tests_properties(minos_replay_production_close PROPERTIES
    LABELS "minos;contract" TIMEOUT 10)

add_executable(minos_run_lifecycle_test run_lifecycle_test.cpp)
target_link_libraries(minos_run_lifecycle_test PRIVATE
    minos_domain)
target_compile_features(minos_run_lifecycle_test PRIVATE cxx_std_20)
set_target_properties(minos_run_lifecycle_test PROPERTIES
    CXX_EXTENSIONS OFF)
if(AYTHER_CLANG_TIDY_COMMAND)
    set_target_properties(minos_run_lifecycle_test PROPERTIES
        CXX_CLANG_TIDY "${AYTHER_CLANG_TIDY_COMMAND}")
endif()
if(MSVC)
    target_compile_options(minos_run_lifecycle_test PRIVATE
        /W4 /WX /permissive- /EHsc)
else()
    target_compile_options(minos_run_lifecycle_test PRIVATE
        -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME minos_run_lifecycle COMMAND minos_run_lifecycle_test)
set_tests_properties(minos_run_lifecycle PROPERTIES
    LABELS "minos;unit" TIMEOUT 10)

add_executable(minos_run_result_separation_test
    run_result_separation_test.cpp)
target_link_libraries(minos_run_result_separation_test PRIVATE
    minos_domain)
target_compile_features(minos_run_result_separation_test PRIVATE cxx_std_20)
set_target_properties(minos_run_result_separation_test PROPERTIES
    CXX_EXTENSIONS OFF)
if(AYTHER_CLANG_TIDY_COMMAND)
    set_target_properties(minos_run_result_separation_test PROPERTIES
        CXX_CLANG_TIDY "${AYTHER_CLANG_TIDY_COMMAND}")
endif()
if(MSVC)
    target_compile_options(minos_run_result_separation_test PRIVATE
        /W4 /WX /permissive- /EHsc)
else()
    target_compile_options(minos_run_result_separation_test PRIVATE
        -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME minos_run_result_separation
    COMMAND minos_run_result_separation_test)
set_tests_properties(minos_run_result_separation PROPERTIES
    LABELS "minos;unit" TIMEOUT 10)

add_executable(minos_session_occupancy_test session_occupancy_test.cpp)
target_link_libraries(minos_session_occupancy_test PRIVATE
    minos_domain)
target_compile_features(minos_session_occupancy_test PRIVATE cxx_std_20)
set_target_properties(minos_session_occupancy_test PROPERTIES
    CXX_EXTENSIONS OFF)
if(AYTHER_CLANG_TIDY_COMMAND)
    set_target_properties(minos_session_occupancy_test PROPERTIES
        CXX_CLANG_TIDY "${AYTHER_CLANG_TIDY_COMMAND}")
endif()
if(MSVC)
    target_compile_options(minos_session_occupancy_test PRIVATE
        /W4 /WX /permissive- /EHsc)
else()
    target_compile_options(minos_session_occupancy_test PRIVATE
        -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME minos_session_occupancy
    COMMAND minos_session_occupancy_test)
set_tests_properties(minos_session_occupancy PROPERTIES
    LABELS "minos;unit" TIMEOUT 10)

add_executable(minos_session_cessation_gate_test
    session_cessation_gate_test.cpp)
target_link_libraries(minos_session_cessation_gate_test PRIVATE
    minos_domain)
target_compile_features(minos_session_cessation_gate_test PRIVATE cxx_std_20)
set_target_properties(minos_session_cessation_gate_test PROPERTIES
    CXX_EXTENSIONS OFF)
if(AYTHER_CLANG_TIDY_COMMAND)
    set_target_properties(minos_session_cessation_gate_test PROPERTIES
        CXX_CLANG_TIDY "${AYTHER_CLANG_TIDY_COMMAND}")
endif()
if(MSVC)
    target_compile_options(minos_session_cessation_gate_test PRIVATE
        /W4 /WX /permissive- /EHsc)
else()
    target_compile_options(minos_session_cessation_gate_test PRIVATE
        -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME minos_session_cessation_gate
    COMMAND minos_session_cessation_gate_test)
set_tests_properties(minos_session_cessation_gate PROPERTIES
    LABELS "minos;unit" TIMEOUT 10)

add_executable(minos_request_registry_test request_registry_test.cpp)
target_link_libraries(minos_request_registry_test PRIVATE
    minos_domain)
target_compile_features(minos_request_registry_test PRIVATE cxx_std_20)
set_target_properties(minos_request_registry_test PROPERTIES
    CXX_EXTENSIONS OFF)
if(AYTHER_CLANG_TIDY_COMMAND)
    set_target_properties(minos_request_registry_test PROPERTIES
        CXX_CLANG_TIDY "${AYTHER_CLANG_TIDY_COMMAND}")
endif()
if(MSVC)
    target_compile_options(minos_request_registry_test PRIVATE
        /W4 /WX /permissive- /EHsc)
else()
    target_compile_options(minos_request_registry_test PRIVATE
        -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME minos_request_registry COMMAND minos_request_registry_test)
set_tests_properties(minos_request_registry PROPERTIES
    LABELS "minos;unit" TIMEOUT 10)

add_executable(minos_intentional_repetition_test
    intentional_repetition_test.cpp)
target_link_libraries(minos_intentional_repetition_test PRIVATE
    minos_domain)
target_compile_features(minos_intentional_repetition_test PRIVATE cxx_std_20)
set_target_properties(minos_intentional_repetition_test PROPERTIES
    CXX_EXTENSIONS OFF)
if(AYTHER_CLANG_TIDY_COMMAND)
    set_target_properties(minos_intentional_repetition_test PROPERTIES
        CXX_CLANG_TIDY "${AYTHER_CLANG_TIDY_COMMAND}")
endif()
if(MSVC)
    target_compile_options(minos_intentional_repetition_test PRIVATE
        /W4 /WX /permissive- /EHsc)
else()
    target_compile_options(minos_intentional_repetition_test PRIVATE
        -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME minos_intentional_repetition
    COMMAND minos_intentional_repetition_test)
set_tests_properties(minos_intentional_repetition PROPERTIES
    LABELS "minos;unit" TIMEOUT 10)

add_executable(minos_take_run_sequence_test take_run_sequence_test.cpp)
target_link_libraries(minos_take_run_sequence_test PRIVATE
    minos_domain)
target_compile_features(minos_take_run_sequence_test PRIVATE cxx_std_20)
set_target_properties(minos_take_run_sequence_test PROPERTIES
    CXX_EXTENSIONS OFF)
if(AYTHER_CLANG_TIDY_COMMAND)
    set_target_properties(minos_take_run_sequence_test PROPERTIES
        CXX_CLANG_TIDY "${AYTHER_CLANG_TIDY_COMMAND}")
endif()
if(MSVC)
    target_compile_options(minos_take_run_sequence_test PRIVATE
        /W4 /WX /permissive- /EHsc)
else()
    target_compile_options(minos_take_run_sequence_test PRIVATE
        -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME minos_take_run_sequence COMMAND minos_take_run_sequence_test)
set_tests_properties(minos_take_run_sequence PROPERTIES
    LABELS "minos;unit" TIMEOUT 10)

add_executable(minos_take_process_sequence_test
    take_process_sequence_test.cpp)
target_link_libraries(minos_take_process_sequence_test PRIVATE
    minos_domain)
target_compile_features(minos_take_process_sequence_test PRIVATE cxx_std_20)
set_target_properties(minos_take_process_sequence_test PROPERTIES
    CXX_EXTENSIONS OFF)
if(AYTHER_CLANG_TIDY_COMMAND)
    set_target_properties(minos_take_process_sequence_test PROPERTIES
        CXX_CLANG_TIDY "${AYTHER_CLANG_TIDY_COMMAND}")
endif()
if(MSVC)
    target_compile_options(minos_take_process_sequence_test PRIVATE
        /W4 /WX /permissive- /EHsc)
else()
    target_compile_options(minos_take_process_sequence_test PRIVATE
        -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME minos_take_process_sequence
    COMMAND minos_take_process_sequence_test)
set_tests_properties(minos_take_process_sequence PROPERTIES
    LABELS "minos;unit" TIMEOUT 10)

add_executable(minos_replay_cancellation_test replay_cancellation_test.cpp)
target_link_libraries(minos_replay_cancellation_test PRIVATE
    minos_domain)
target_compile_features(minos_replay_cancellation_test PRIVATE cxx_std_20)
set_target_properties(minos_replay_cancellation_test PROPERTIES
    CXX_EXTENSIONS OFF)
if(AYTHER_CLANG_TIDY_COMMAND)
    set_target_properties(minos_replay_cancellation_test PROPERTIES
        CXX_CLANG_TIDY "${AYTHER_CLANG_TIDY_COMMAND}")
endif()
if(MSVC)
    target_compile_options(minos_replay_cancellation_test PRIVATE
        /W4 /WX /permissive- /EHsc)
else()
    target_compile_options(minos_replay_cancellation_test PRIVATE
        -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME minos_replay_cancellation
    COMMAND minos_replay_cancellation_test)
set_tests_properties(minos_replay_cancellation PROPERTIES
    LABELS "minos;integration" TIMEOUT 10)

add_executable(minos_replay_terminal_arbiter_test
    replay_terminal_arbiter_test.cpp)
target_link_libraries(minos_replay_terminal_arbiter_test PRIVATE
    minos_domain)
target_compile_features(minos_replay_terminal_arbiter_test PRIVATE cxx_std_20)
set_target_properties(minos_replay_terminal_arbiter_test PROPERTIES
    CXX_EXTENSIONS OFF)
if(AYTHER_CLANG_TIDY_COMMAND)
    set_target_properties(minos_replay_terminal_arbiter_test PROPERTIES
        CXX_CLANG_TIDY "${AYTHER_CLANG_TIDY_COMMAND}")
endif()
if(MSVC)
    target_compile_options(minos_replay_terminal_arbiter_test PRIVATE
        /W4 /WX /permissive- /EHsc)
else()
    target_compile_options(minos_replay_terminal_arbiter_test PRIVATE
        -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME minos_replay_terminal_arbiter
    COMMAND minos_replay_terminal_arbiter_test)
set_tests_properties(minos_replay_terminal_arbiter PROPERTIES
    LABELS "minos;unit" TIMEOUT 10)

add_executable(minos_evidence_close_test evidence_close_test.cpp)
target_link_libraries(minos_evidence_close_test PRIVATE
    minos_domain)
target_compile_features(minos_evidence_close_test PRIVATE cxx_std_20)
set_target_properties(minos_evidence_close_test PROPERTIES
    CXX_EXTENSIONS OFF)
if(AYTHER_CLANG_TIDY_COMMAND)
    set_target_properties(minos_evidence_close_test PROPERTIES
        CXX_CLANG_TIDY "${AYTHER_CLANG_TIDY_COMMAND}")
endif()
if(MSVC)
    target_compile_options(minos_evidence_close_test PRIVATE
        /W4 /WX /permissive- /EHsc)
else()
    target_compile_options(minos_evidence_close_test PRIVATE
        -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME minos_evidence_close COMMAND minos_evidence_close_test)
set_tests_properties(minos_evidence_close PROPERTIES
    LABELS "minos;unit" TIMEOUT 10)

add_executable(minos_process_cessation_test process_cessation_test.cpp)
target_link_libraries(minos_process_cessation_test PRIVATE
    minos_domain)
target_compile_features(minos_process_cessation_test PRIVATE cxx_std_20)
set_target_properties(minos_process_cessation_test PROPERTIES
    CXX_EXTENSIONS OFF)
if(AYTHER_CLANG_TIDY_COMMAND)
    set_target_properties(minos_process_cessation_test PROPERTIES
        CXX_CLANG_TIDY "${AYTHER_CLANG_TIDY_COMMAND}")
endif()
if(MSVC)
    target_compile_options(minos_process_cessation_test PRIVATE
        /W4 /WX /permissive- /EHsc)
else()
    target_compile_options(minos_process_cessation_test PRIVATE
        -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME minos_process_cessation
    COMMAND minos_process_cessation_test)
set_tests_properties(minos_process_cessation PROPERTIES
    LABELS "minos;unit" TIMEOUT 10)

add_executable(minos_capability_gate_test capability_gate_test.cpp)
target_link_libraries(minos_capability_gate_test PRIVATE
    minos_domain)
target_compile_features(minos_capability_gate_test PRIVATE cxx_std_20)
set_target_properties(minos_capability_gate_test PROPERTIES
    CXX_EXTENSIONS OFF)
if(AYTHER_CLANG_TIDY_COMMAND)
    set_target_properties(minos_capability_gate_test PROPERTIES
        CXX_CLANG_TIDY "${AYTHER_CLANG_TIDY_COMMAND}")
endif()
if(MSVC)
    target_compile_options(minos_capability_gate_test PRIVATE
        /W4 /WX /permissive- /EHsc)
else()
    target_compile_options(minos_capability_gate_test PRIVATE
        -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME minos_capability_gate COMMAND minos_capability_gate_test)
set_tests_properties(minos_capability_gate PROPERTIES
    LABELS "minos;unit" TIMEOUT 10)

add_executable(minos_capability_report_test capability_report_test.cpp)
target_link_libraries(minos_capability_report_test PRIVATE
    minos_domain)
target_compile_features(minos_capability_report_test PRIVATE cxx_std_20)
set_target_properties(minos_capability_report_test PROPERTIES
    CXX_EXTENSIONS OFF)
if(AYTHER_CLANG_TIDY_COMMAND)
    set_target_properties(minos_capability_report_test PROPERTIES
        CXX_CLANG_TIDY "${AYTHER_CLANG_TIDY_COMMAND}")
endif()
if(MSVC)
    target_compile_options(minos_capability_report_test PRIVATE
        /W4 /WX /permissive- /EHsc)
else()
    target_compile_options(minos_capability_report_test PRIVATE
        -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME minos_capability_report
    COMMAND minos_capability_report_test)
set_tests_properties(minos_capability_report PROPERTIES
    LABELS "minos;unit;protocol" TIMEOUT 10)

add_executable(minos_preparation_watchdog_test
    preparation_watchdog_test.cpp)
target_link_libraries(minos_preparation_watchdog_test PRIVATE
    minos_domain)
target_compile_features(minos_preparation_watchdog_test PRIVATE cxx_std_20)
set_target_properties(minos_preparation_watchdog_test PROPERTIES
    CXX_EXTENSIONS OFF)
if(AYTHER_CLANG_TIDY_COMMAND)
    set_target_properties(minos_preparation_watchdog_test PROPERTIES
        CXX_CLANG_TIDY "${AYTHER_CLANG_TIDY_COMMAND}")
endif()
if(MSVC)
    target_compile_options(minos_preparation_watchdog_test PRIVATE
        /W4 /WX /permissive- /EHsc)
else()
    target_compile_options(minos_preparation_watchdog_test PRIVATE
        -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME minos_preparation_watchdog
    COMMAND minos_preparation_watchdog_test)
set_tests_properties(minos_preparation_watchdog PROPERTIES
    LABELS "minos;unit" TIMEOUT 10)

add_executable(minos_playback_watchdog_test
    playback_watchdog_test.cpp)
target_link_libraries(minos_playback_watchdog_test PRIVATE
    minos_domain)
target_compile_features(minos_playback_watchdog_test PRIVATE cxx_std_20)
set_target_properties(minos_playback_watchdog_test PROPERTIES
    CXX_EXTENSIONS OFF)
if(AYTHER_CLANG_TIDY_COMMAND)
    set_target_properties(minos_playback_watchdog_test PROPERTIES
        CXX_CLANG_TIDY "${AYTHER_CLANG_TIDY_COMMAND}")
endif()
if(MSVC)
    target_compile_options(minos_playback_watchdog_test PRIVATE
        /W4 /WX /permissive- /EHsc)
else()
    target_compile_options(minos_playback_watchdog_test PRIVATE
        -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME minos_playback_watchdog
    COMMAND minos_playback_watchdog_test)
set_tests_properties(minos_playback_watchdog PROPERTIES
    LABELS "minos;unit" TIMEOUT 10)

add_executable(minos_closing_watchdog_test
    closing_watchdog_test.cpp)
target_link_libraries(minos_closing_watchdog_test PRIVATE
    minos_domain)
target_compile_features(minos_closing_watchdog_test PRIVATE cxx_std_20)
set_target_properties(minos_closing_watchdog_test PROPERTIES
    CXX_EXTENSIONS OFF)
if(AYTHER_CLANG_TIDY_COMMAND)
    set_target_properties(minos_closing_watchdog_test PROPERTIES
        CXX_CLANG_TIDY "${AYTHER_CLANG_TIDY_COMMAND}")
endif()
if(MSVC)
    target_compile_options(minos_closing_watchdog_test PRIVATE
        /W4 /WX /permissive- /EHsc)
else()
    target_compile_options(minos_closing_watchdog_test PRIVATE
        -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME minos_closing_watchdog
    COMMAND minos_closing_watchdog_test)
set_tests_properties(minos_closing_watchdog PROPERTIES
    LABELS "minos;unit" TIMEOUT 10)

add_executable(minos_cancellation_window_test
    cancellation_window_test.cpp)
target_link_libraries(minos_cancellation_window_test PRIVATE
    minos_domain)
target_compile_features(minos_cancellation_window_test PRIVATE cxx_std_20)
set_target_properties(minos_cancellation_window_test PROPERTIES
    CXX_EXTENSIONS OFF)
if(AYTHER_CLANG_TIDY_COMMAND)
    set_target_properties(minos_cancellation_window_test PROPERTIES
        CXX_CLANG_TIDY "${AYTHER_CLANG_TIDY_COMMAND}")
endif()
if(MSVC)
    target_compile_options(minos_cancellation_window_test PRIVATE
        /W4 /WX /permissive- /EHsc)
else()
    target_compile_options(minos_cancellation_window_test PRIVATE
        -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME minos_cancellation_window
    COMMAND minos_cancellation_window_test)
set_tests_properties(minos_cancellation_window PROPERTIES
    LABELS "minos;unit" TIMEOUT 10)

add_executable(minos_control_message_test control_message_test.cpp)
target_link_libraries(minos_control_message_test PRIVATE
    minos_model_toml)
target_compile_features(minos_control_message_test PRIVATE cxx_std_20)
set_target_properties(minos_control_message_test PROPERTIES CXX_EXTENSIONS OFF)
if(MSVC)
    target_compile_options(minos_control_message_test PRIVATE
        /W4 /WX /permissive- /EHsc)
else()
    target_compile_options(minos_control_message_test PRIVATE
        -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME minos_control_message COMMAND minos_control_message_test)
set_tests_properties(minos_control_message PROPERTIES
    LABELS "minos;contract" TIMEOUT 10)

add_executable(minos_fact_batch_test fact_batch_test.cpp)
target_link_libraries(minos_fact_batch_test PRIVATE
    minos_model_toml)
target_compile_features(minos_fact_batch_test PRIVATE cxx_std_20)
set_target_properties(minos_fact_batch_test PROPERTIES CXX_EXTENSIONS OFF)
if(MSVC)
    target_compile_options(minos_fact_batch_test PRIVATE
        /W4 /WX /permissive- /EHsc)
else()
    target_compile_options(minos_fact_batch_test PRIVATE
        -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME minos_fact_batch COMMAND minos_fact_batch_test)
set_tests_properties(minos_fact_batch PROPERTIES
    LABELS "minos;contract" TIMEOUT 10)

add_executable(minos_pcm_message_test pcm_message_test.cpp)
target_link_libraries(minos_pcm_message_test PRIVATE
    minos_model_toml)
target_compile_features(minos_pcm_message_test PRIVATE cxx_std_20)
set_target_properties(minos_pcm_message_test PROPERTIES CXX_EXTENSIONS OFF)
if(MSVC)
    target_compile_options(minos_pcm_message_test PRIVATE
        /W4 /WX /permissive- /EHsc)
else()
    target_compile_options(minos_pcm_message_test PRIVATE
        -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME minos_pcm_message COMMAND minos_pcm_message_test)
set_tests_properties(minos_pcm_message PROPERTIES
    LABELS "minos;contract" TIMEOUT 10)

add_executable(minos_pcm_capture_limits_test pcm_capture_limits_test.cpp)
target_link_libraries(minos_pcm_capture_limits_test PRIVATE
    minos_model_toml)
target_compile_features(minos_pcm_capture_limits_test PRIVATE cxx_std_20)
set_target_properties(minos_pcm_capture_limits_test PROPERTIES
    CXX_EXTENSIONS OFF)
if(MSVC)
    target_compile_options(minos_pcm_capture_limits_test PRIVATE
        /W4 /WX /permissive- /EHsc)
else()
    target_compile_options(minos_pcm_capture_limits_test PRIVATE
        -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME minos_pcm_capture_limits
    COMMAND minos_pcm_capture_limits_test)
set_tests_properties(minos_pcm_capture_limits PROPERTIES
    LABELS "minos;integration;limits" TIMEOUT 10)

add_executable(minos_evidence_quota_test evidence_quota_test.cpp)
target_link_libraries(minos_evidence_quota_test PRIVATE
    minos_evidence)
target_compile_features(minos_evidence_quota_test PRIVATE cxx_std_20)
set_target_properties(minos_evidence_quota_test PROPERTIES
    CXX_EXTENSIONS OFF)
if(AYTHER_CLANG_TIDY_COMMAND)
    set_target_properties(minos_evidence_quota_test PROPERTIES
        CXX_CLANG_TIDY "${AYTHER_CLANG_TIDY_COMMAND}")
endif()
if(MSVC)
    target_compile_options(minos_evidence_quota_test PRIVATE
        /W4 /WX /permissive- /EHsc)
else()
    target_compile_options(minos_evidence_quota_test PRIVATE
        -Wall -Wextra -Wpedantic -Werror)
endif()
if(WIN32)
    add_custom_command(TARGET minos_evidence_quota_test POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "$<IF:$<CONFIG:Debug>,${qa_toml_dll_debug},${qa_toml_dll_release}>"
            "$<TARGET_FILE_DIR:minos_evidence_quota_test>" VERBATIM)
endif()
add_test(NAME minos_evidence_quota
    COMMAND minos_evidence_quota_test)
set_tests_properties(minos_evidence_quota PROPERTIES
    LABELS "minos;integration;limits;fault" TIMEOUT 10)

if(WIN32)
    add_executable(minos_inherited_channel_test inherited_channel_test.cpp)
    target_link_libraries(minos_inherited_channel_test PRIVATE
        minos_transport)
    target_compile_features(minos_inherited_channel_test PRIVATE cxx_std_20)
    set_target_properties(minos_inherited_channel_test PROPERTIES
        CXX_EXTENSIONS OFF)
    if(MSVC)
        target_compile_options(minos_inherited_channel_test PRIVATE
            /W4 /WX /permissive- /EHsc)
    else()
        target_compile_options(minos_inherited_channel_test PRIVATE
            -Wall -Wextra -Wpedantic -Werror)
    endif()
    add_test(NAME minos_inherited_channel
        COMMAND minos_inherited_channel_test)
    set_tests_properties(minos_inherited_channel PROPERTIES
        LABELS "minos;integration" TIMEOUT 15)

    add_executable(minos_channel_disconnect_latency_test
        channel_disconnect_latency_test.cpp)
    target_link_libraries(minos_channel_disconnect_latency_test PRIVATE
        minos_transport)
    target_compile_features(minos_channel_disconnect_latency_test PRIVATE
        cxx_std_20)
    set_target_properties(minos_channel_disconnect_latency_test PROPERTIES
        CXX_EXTENSIONS OFF)
    if(AYTHER_CLANG_TIDY_COMMAND)
        set_target_properties(minos_channel_disconnect_latency_test PROPERTIES
            CXX_CLANG_TIDY "${AYTHER_CLANG_TIDY_COMMAND}")
    endif()
    if(MSVC)
        target_compile_options(minos_channel_disconnect_latency_test PRIVATE
            /W4 /WX /permissive- /EHsc)
    else()
        target_compile_options(minos_channel_disconnect_latency_test PRIVATE
            -Wall -Wextra -Wpedantic -Werror)
    endif()
    add_test(NAME minos_channel_disconnect_latency
        COMMAND minos_channel_disconnect_latency_test)
    set_tests_properties(minos_channel_disconnect_latency PROPERTIES
        LABELS "minos;integration;limits;fault" TIMEOUT 15)

    add_executable(minos_runtime_process_test runtime_process_test.cpp)
    target_link_libraries(minos_runtime_process_test PRIVATE
        minos_transport)
    target_compile_features(minos_runtime_process_test PRIVATE cxx_std_20)
    set_target_properties(minos_runtime_process_test PROPERTIES
        CXX_EXTENSIONS OFF)
    if(AYTHER_CLANG_TIDY_COMMAND)
        set_target_properties(minos_runtime_process_test PROPERTIES
            CXX_CLANG_TIDY "${AYTHER_CLANG_TIDY_COMMAND}")
    endif()
    if(MSVC)
        target_compile_options(minos_runtime_process_test PRIVATE
            /W4 /WX /permissive- /EHsc)
    else()
        target_compile_options(minos_runtime_process_test PRIVATE
            -Wall -Wextra -Wpedantic -Werror)
    endif()
    add_test(NAME minos_runtime_process COMMAND minos_runtime_process_test)
    set_tests_properties(minos_runtime_process PROPERTIES
        LABELS "minos;integration" TIMEOUT 15)

    add_executable(minos_separated_channel_drain_test
        separated_channel_drain_test.cpp)
    target_link_libraries(minos_separated_channel_drain_test PRIVATE
        minos_transport)
    target_compile_features(minos_separated_channel_drain_test PRIVATE
        cxx_std_20)
    set_target_properties(minos_separated_channel_drain_test PROPERTIES
        CXX_EXTENSIONS OFF)
    if(AYTHER_CLANG_TIDY_COMMAND)
        set_target_properties(minos_separated_channel_drain_test PROPERTIES
            CXX_CLANG_TIDY "${AYTHER_CLANG_TIDY_COMMAND}")
    endif()
    if(MSVC)
        target_compile_options(minos_separated_channel_drain_test PRIVATE
            /W4 /WX /permissive- /EHsc)
    else()
        target_compile_options(minos_separated_channel_drain_test PRIVATE
            -Wall -Wextra -Wpedantic -Werror)
    endif()
    add_test(NAME minos_separated_channel_drain
        COMMAND minos_separated_channel_drain_test)
    set_tests_properties(minos_separated_channel_drain PROPERTIES
        LABELS "minos;integration" TIMEOUT 15)

    add_executable(minos_cancellation_message_test
        cancellation_message_test.cpp)
    target_link_libraries(minos_cancellation_message_test PRIVATE
        minos_model_toml minos_transport)
    target_compile_features(minos_cancellation_message_test PRIVATE
        cxx_std_20)
    set_target_properties(minos_cancellation_message_test PROPERTIES
        CXX_EXTENSIONS OFF)
    if(AYTHER_CLANG_TIDY_COMMAND)
        set_target_properties(minos_cancellation_message_test PROPERTIES
            CXX_CLANG_TIDY "${AYTHER_CLANG_TIDY_COMMAND}")
    endif()
    if(MSVC)
        target_compile_options(minos_cancellation_message_test PRIVATE
            /W4 /WX /permissive- /EHsc)
    else()
        target_compile_options(minos_cancellation_message_test PRIVATE
            -Wall -Wextra -Wpedantic -Werror)
    endif()
    add_test(NAME minos_cancellation_message
        COMMAND minos_cancellation_message_test)
    set_tests_properties(minos_cancellation_message PROPERTIES
        LABELS "minos;integration;protocol" TIMEOUT 15)
endif()

# Input preparation only. No link to Engine, Runtime or an audio backend.
add_executable(minos_known_pcm_fixture known_pcm_fixture.cpp)
target_compile_features(minos_known_pcm_fixture PRIVATE cxx_std_20)
set_target_properties(minos_known_pcm_fixture PROPERTIES CXX_EXTENSIONS OFF)
if(MSVC)
    target_compile_options(minos_known_pcm_fixture PRIVATE /W4 /WX /permissive- /EHsc)
else()
    target_compile_options(minos_known_pcm_fixture PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()

foreach(mode IN ITEMS block errors)
    add_test(NAME minos_known_pcm_${mode}
        COMMAND ${CMAKE_COMMAND}
            "-DFIXTURE_EXE=$<TARGET_FILE:minos_known_pcm_fixture>"
            "-DOUTPUT_ROOT=${CMAKE_CURRENT_BINARY_DIR}/results/$<CONFIG>"
            "-DMODE=${mode}"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/known_pcm_test.cmake")
    set_tests_properties(minos_known_pcm_${mode} PROPERTIES
        LABELS "minos;fixture" TIMEOUT 15)
endforeach()

add_executable(minos_provider_options_test provider_options_test.cpp)
target_link_libraries(minos_provider_options_test PRIVATE minos_cli minos_materials)
set_target_properties(minos_provider_options_test PROPERTIES CXX_EXTENSIONS OFF)
add_test(NAME minos_provider_options COMMAND minos_provider_options_test)
set_tests_properties(minos_provider_options PROPERTIES
    LABELS "minos;cli;unit" TIMEOUT 15)

add_executable(minos_tessera_qa_session_test tessera_qa_session_test.cpp)
target_link_libraries(minos_tessera_qa_session_test PRIVATE minos_cli minos_materials)
set_target_properties(minos_tessera_qa_session_test PROPERTIES CXX_EXTENSIONS OFF)
add_test(NAME minos_tessera_qa_session COMMAND minos_tessera_qa_session_test)
set_tests_properties(minos_tessera_qa_session PROPERTIES
    LABELS "minos;cli;unit;minos-integration" TIMEOUT 15)

add_executable(minos_provider_probe_test provider_probe_test.cpp)
target_link_libraries(minos_provider_probe_test PRIVATE minos_cli minos_materials)
set_target_properties(minos_provider_probe_test PROPERTIES CXX_EXTENSIONS OFF)
add_test(NAME minos_provider_probe COMMAND minos_provider_probe_test "$<TARGET_FILE:ayther_runtime>")
set_tests_properties(minos_provider_probe PROPERTIES
    LABELS "minos;cli;contract" TIMEOUT 15)

add_executable(minos_family_list_test family_list_test.cpp)
target_link_libraries(minos_family_list_test PRIVATE minos_domain)
set_target_properties(minos_family_list_test PROPERTIES CXX_EXTENSIONS OFF)
add_test(NAME minos_family_list COMMAND minos_family_list_test)
set_tests_properties(minos_family_list PROPERTIES
    LABELS "minos;unit" TIMEOUT 15)

add_executable(minos_execution_identity_test execution_identity_test.cpp)
target_link_libraries(minos_execution_identity_test PRIVATE minos_cli minos_materials)
set_target_properties(minos_execution_identity_test PROPERTIES CXX_EXTENSIONS OFF)
add_test(NAME minos_execution_identity COMMAND minos_execution_identity_test)
set_tests_properties(minos_execution_identity PROPERTIES
    LABELS "minos;cli;unit" TIMEOUT 15)

add_executable(minos_provider_timing_test provider_timing_test.cpp)
target_link_libraries(minos_provider_timing_test PRIVATE minos_cli minos_materials)
set_target_properties(minos_provider_timing_test PROPERTIES CXX_EXTENSIONS OFF)
add_test(NAME minos_provider_timing COMMAND minos_provider_timing_test)
set_tests_properties(minos_provider_timing PROPERTIES
    LABELS "minos;cli;unit" TIMEOUT 15)

add_executable(minos_recording_v11_test recording_v11_test.cpp)
target_link_libraries(minos_recording_v11_test PRIVATE minos_domain Ayther::engine)
set_target_properties(minos_recording_v11_test PROPERTIES CXX_EXTENSIONS OFF)
if(AYTHER_CLANG_TIDY_COMMAND)
    set_target_properties(minos_recording_v11_test PROPERTIES
        CXX_CLANG_TIDY "${AYTHER_CLANG_TIDY_COMMAND}")
endif()
add_test(NAME minos_recording_v11 COMMAND minos_recording_v11_test)
set_tests_properties(minos_recording_v11 PROPERTIES
    LABELS "minos;unit" TIMEOUT 15)

add_executable(minos_timeline_grammar_v2_test timeline_grammar_v2_test.cpp)
target_link_libraries(minos_timeline_grammar_v2_test PRIVATE minos_domain)
target_compile_features(minos_timeline_grammar_v2_test PRIVATE cxx_std_20)
set_target_properties(minos_timeline_grammar_v2_test PROPERTIES CXX_EXTENSIONS OFF)
if(AYTHER_CLANG_TIDY_COMMAND)
    set_target_properties(minos_timeline_grammar_v2_test PROPERTIES
        CXX_CLANG_TIDY "${AYTHER_CLANG_TIDY_COMMAND}")
endif()
if(MSVC)
    target_compile_options(minos_timeline_grammar_v2_test PRIVATE /W4 /WX /permissive- /EHsc)
else()
    target_compile_options(minos_timeline_grammar_v2_test PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME minos_timeline_grammar_v2 COMMAND minos_timeline_grammar_v2_test)
set_tests_properties(minos_timeline_grammar_v2 PROPERTIES
    LABELS "minos;unit" TIMEOUT 15)

if(Ayther_HAS_TESSERA)
    add_executable(minos_tessera_md004_fixture
        tessera_md004_fixture.cpp
        "${CMAKE_SOURCE_DIR}/src/native_session_config.cpp")
    target_include_directories(minos_tessera_md004_fixture PRIVATE "${CMAKE_SOURCE_DIR}/src")
    target_link_libraries(minos_tessera_md004_fixture PRIVATE
        minos_domain Ayther::engine zstd::libzstd)
    target_compile_features(minos_tessera_md004_fixture PRIVATE cxx_std_20)
    set_target_properties(minos_tessera_md004_fixture PROPERTIES CXX_EXTENSIONS OFF)
    if(AYTHER_CLANG_TIDY_COMMAND)
        set_target_properties(minos_tessera_md004_fixture PROPERTIES
            CXX_CLANG_TIDY "${AYTHER_CLANG_TIDY_COMMAND}")
    endif()
    if(MSVC)
        target_compile_options(minos_tessera_md004_fixture PRIVATE /W4 /WX /permissive- /EHsc)
    else()
        target_compile_options(minos_tessera_md004_fixture PRIVATE -Wall -Wextra -Wpedantic -Werror)
    endif()
    add_test(NAME minos_tessera_md004_fixture
        COMMAND minos_tessera_md004_fixture
            "${CMAKE_CURRENT_BINARY_DIR}/fixtures/$<CONFIG>/md004")
    set_tests_properties(minos_tessera_md004_fixture PROPERTIES
        LABELS "minos;fixture" TIMEOUT 30
        FIXTURES_SETUP minos_tessera_md004)

    if(AYTHER_RUNTIME_QA)
        add_test(NAME minos_tessera_replay_integration
        COMMAND ${CMAKE_COMMAND}
            "-DCHECK_EXE=$<TARGET_FILE:minos>"
            "-DRUNTIME_EXE=$<TARGET_FILE:ayther_runtime>"
            "-DCORE_DLL=$<TARGET_FILE:synthetic_libretro_core>"
            "-DROM_FILE=${CMAKE_CURRENT_BINARY_DIR}/fixtures/$<CONFIG>/md004/md004-synthetic.md"
            "-DTAKE_FILE=${CMAKE_CURRENT_BINARY_DIR}/fixtures/$<CONFIG>/md004/md004-tessera.arp"
            "-DBROKEN_TAKE_FILE=${CMAKE_CURRENT_BINARY_DIR}/fixtures/$<CONFIG>/md004/md004-tessera-rejected-state.arp"
            "-DTEST_ROOT=${CMAKE_CURRENT_BINARY_DIR}/tessera-replay/$<CONFIG>"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/tessera_replay_integration_test.cmake")
    set_tests_properties(minos_tessera_replay_integration PROPERTIES
        LABELS "minos;cli;runtime;engine;integration;minos-integration"
        TIMEOUT 60 FIXTURES_REQUIRED minos_tessera_md004
        ENVIRONMENT
            "SDL_AUDIO_DRIVER=dummy;SDL_AUDIO_FREQUENCY=48000;SDL_AUDIO_CHANNELS=2;SDL_AUDIO_DEVICE_SAMPLE_FRAMES=512")

    add_test(NAME minos_tessera_timeline_pack_integration
        COMMAND ${CMAKE_COMMAND}
            "-DCHECK_EXE=$<TARGET_FILE:minos>"
            "-DRUNTIME_EXE=$<TARGET_FILE:ayther_runtime>"
            "-DCORE_DLL=$<TARGET_FILE:synthetic_libretro_core>"
            "-DROM_FILE=${CMAKE_CURRENT_BINARY_DIR}/fixtures/$<CONFIG>/md004/md004-synthetic.md"
            "-DTAKE_FILE=${CMAKE_CURRENT_BINARY_DIR}/fixtures/$<CONFIG>/md004/md004-tessera.arp"
            "-DPACK_FILE=${CMAKE_CURRENT_BINARY_DIR}/fixtures/$<CONFIG>/md004/md004-tessera.ay"
            "-DTRUST_REGISTRY=${CMAKE_CURRENT_BINARY_DIR}/fixtures/$<CONFIG>/md004/md004-tessera-trust.toml"
            "-DTIMELINE_POWERON=${CMAKE_CURRENT_BINARY_DIR}/fixtures/$<CONFIG>/md004/md004-timeline-poweron.toml"
            "-DTIMELINE_STATE=${CMAKE_CURRENT_BINARY_DIR}/fixtures/$<CONFIG>/md004/md004-timeline-state.toml"
            "-DTEST_ROOT=${CMAKE_CURRENT_BINARY_DIR}/tessera-timeline-pack/$<CONFIG>"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/tessera_timeline_pack_integration_test.cmake")
    set_tests_properties(minos_tessera_timeline_pack_integration PROPERTIES
        LABELS "minos;cli;runtime;engine;integration;minos-integration"
        TIMEOUT 90 FIXTURES_REQUIRED minos_tessera_md004
        ENVIRONMENT
            "SDL_AUDIO_DRIVER=dummy;SDL_AUDIO_FREQUENCY=48000;SDL_AUDIO_CHANNELS=2;SDL_AUDIO_DEVICE_SAMPLE_FRAMES=512")

    add_test(NAME minos_tessera_inspection_close_integration
        COMMAND ${CMAKE_COMMAND}
            "-DCHECK_EXE=$<TARGET_FILE:minos>"
            "-DRUNTIME_EXE=$<TARGET_FILE:ayther_runtime>"
            "-DCORE_DLL=$<TARGET_FILE:synthetic_libretro_core>"
            "-DROM_FILE=${CMAKE_CURRENT_BINARY_DIR}/fixtures/$<CONFIG>/md004/md004-synthetic.md"
            "-DTAKE_FILE=${CMAKE_CURRENT_BINARY_DIR}/fixtures/$<CONFIG>/md004/md004-tessera.arp"
            "-DTEST_ROOT=${CMAKE_CURRENT_BINARY_DIR}/tessera-inspection-close/$<CONFIG>"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/tessera_inspection_close_integration_test.cmake")
    set_tests_properties(minos_tessera_inspection_close_integration PROPERTIES
        LABELS "minos;cli;runtime;engine;integration;minos-integration"
        TIMEOUT 90 FIXTURES_REQUIRED minos_tessera_md004
        ENVIRONMENT
            "SDL_AUDIO_DRIVER=dummy;SDL_AUDIO_FREQUENCY=48000;SDL_AUDIO_CHANNELS=2;SDL_AUDIO_DEVICE_SAMPLE_FRAMES=512")

    add_executable(minos_tessera_fm_seed_test tessera_fm_seed_test.cpp)
    target_link_libraries(minos_tessera_fm_seed_test PRIVATE minos_evidence minos_model_toml)
    target_compile_features(minos_tessera_fm_seed_test PRIVATE cxx_std_20)
    set_target_properties(minos_tessera_fm_seed_test PROPERTIES CXX_EXTENSIONS OFF)
    if(AYTHER_CLANG_TIDY_COMMAND)
        set_target_properties(minos_tessera_fm_seed_test PROPERTIES
            CXX_CLANG_TIDY "${AYTHER_CLANG_TIDY_COMMAND}")
    endif()
    if(MSVC)
        target_compile_options(minos_tessera_fm_seed_test PRIVATE /W4 /WX /permissive- /EHsc)
    else()
        target_compile_options(minos_tessera_fm_seed_test PRIVATE -Wall -Wextra -Wpedantic -Werror)
    endif()
    add_test(NAME minos_tessera_fm_seed_integration
        COMMAND minos_tessera_fm_seed_test
            "$<TARGET_FILE:minos>"
            "$<TARGET_FILE:ayther_runtime>"
            "${CMAKE_CURRENT_BINARY_DIR}/fixtures/$<CONFIG>/md004/md004-synthetic.md"
            "${CMAKE_CURRENT_BINARY_DIR}/fixtures/$<CONFIG>/md004/md004-ref-v9.arp"
            "${CMAKE_CURRENT_BINARY_DIR}/fixtures/$<CONFIG>/md004/md004-tessera.arp"
            "${CMAKE_CURRENT_BINARY_DIR}/fixtures/$<CONFIG>/md004/md004-timeline-fm.toml"
            "${CMAKE_CURRENT_BINARY_DIR}/fixtures/$<CONFIG>/md004/md004-tessera.ay")
    set_tests_properties(minos_tessera_fm_seed_integration PROPERTIES
        LABELS "minos;cli;runtime;engine;integration;minos-integration"
        TIMEOUT 90 FIXTURES_REQUIRED minos_tessera_md004
        ENVIRONMENT
            "SDL_AUDIO_DRIVER=dummy;SDL_AUDIO_FREQUENCY=48000;SDL_AUDIO_CHANNELS=2;SDL_AUDIO_DEVICE_SAMPLE_FRAMES=512")
    endif()

    if(AYTHER_ENABLE_GPU_TESTS)
        add_test(NAME minos_tessera_visible_close_integration
            COMMAND "${CMAKE_COMMAND}" -E env
                "SDL_AUDIO_DRIVER=dummy"
                "$<TARGET_FILE:minos>" check
                --runtime "$<TARGET_FILE:ayther_runtime>"
                --provider tessera
                --rom "${CMAKE_CURRENT_BINARY_DIR}/fixtures/$<CONFIG>/md004/md004-synthetic.md"
                --take "${CMAKE_CURRENT_BINARY_DIR}/fixtures/$<CONFIG>/md004/md004-tessera.arp"
                --presentation window
                --at-end close
                --output "${CMAKE_CURRENT_BINARY_DIR}/tessera-visible-close/$<CONFIG>"
                --request-id "md004-tessera-visible-close"
                --language es)
        set_tests_properties(minos_tessera_visible_close_integration PROPERTIES
            LABELS "minos;gpu;integration"
            TIMEOUT 90 RUN_SERIAL TRUE FIXTURES_REQUIRED minos_tessera_md004)
    endif()
endif()

add_test(NAME minos_docs_contract
    COMMAND ${CMAKE_COMMAND}
        "-DSOURCE_ROOT=${PROJECT_SOURCE_DIR}"
        "-DMINOS_EXE=$<TARGET_FILE:minos>"
        "-DRUNTIME_EXE=$<TARGET_FILE:ayther_runtime>"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/docs_contract_test.cmake")
set_tests_properties(minos_docs_contract PROPERTIES
    LABELS "minos;contract" TIMEOUT 15)

if(AYTHER_CLANG_TIDY_COMMAND)
    get_property(minos_build_targets DIRECTORY PROPERTY BUILDSYSTEM_TARGETS)
    foreach(minos_target IN LISTS minos_build_targets)
        if(minos_target MATCHES "^minos_")
            get_target_property(minos_target_tidy
                ${minos_target} CXX_CLANG_TIDY)
            if(NOT minos_target_tidy)
                message(FATAL_ERROR
                    "Audio QA target '${minos_target}' is outside clang-tidy")
            endif()
        endif()
    endforeach()
endif()
