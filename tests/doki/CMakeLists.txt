# Spec 002 (plan §5.14): the pure parts of the launcher, tested without GPU.
function(doki_test name)
    add_executable(doki_${name}_tests ${name}_test.cpp)
    target_link_libraries(doki_${name}_tests PRIVATE doki_model)
    set_target_properties(doki_${name}_tests PROPERTIES
        CXX_EXTENSIONS OFF RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)
    add_test(NAME doki_${name} COMMAND doki_${name}_tests ${ARGN})
    set_tests_properties(doki_${name} PROPERTIES
        LABELS "qa;launcher;unit" TIMEOUT 30)
endfunction()

doki_test(launcher_messages "$<TARGET_FILE:minos>")
doki_test(launcher_model "$<TARGET_FILE:minos>")
doki_test(environment_resolver "$<TARGET_FILE:minos>")
doki_test(launcher_runner)
doki_test(launcher_view "$<TARGET_FILE:minos>")
doki_test(serve_client "$<TARGET_FILE:minos>")
doki_test(describe_dynamic)
doki_test(validation_cycle)
doki_test(launch_prefill "$<TARGET_FILE:minos>")
doki_test(serve_error "$<TARGET_FILE:minos>")
doki_test(validation_parity "$<TARGET_FILE:minos>" "${CMAKE_SOURCE_DIR}/tests/minos/fixtures")
doki_test(open_files_audit "$<TARGET_FILE:minos>")
doki_test(perf_budget "$<TARGET_FILE:minos>")
# BR-171: regenerates the correspondence with the beta.8 inventory in the build tree.
add_executable(doki_option_coverage_tests
    option_coverage_test.cpp
    "${CMAKE_SOURCE_DIR}/tools/doki/option_correspondence.cpp")
target_include_directories(doki_option_coverage_tests PRIVATE "${CMAKE_SOURCE_DIR}/tools/doki")
target_link_libraries(doki_option_coverage_tests PRIVATE doki_model minos_cli tomlplusplus::tomlplusplus)
if(DEFINED AYTHER_RUNTIME_GENERATED_DIR)
    target_include_directories(doki_option_coverage_tests PRIVATE "${AYTHER_RUNTIME_GENERATED_DIR}")
    target_compile_definitions(doki_option_coverage_tests PRIVATE doki_HAS_RUNTIME_VERSION=1)
endif()
set_target_properties(doki_option_coverage_tests PROPERTIES
    CXX_EXTENSIONS OFF RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)
add_test(NAME doki_option_coverage COMMAND doki_option_coverage_tests
    "${CMAKE_CURRENT_LIST_DIR}/../minos/fixtures/rf1-option-inventory-beta8.toml"
    "${CMAKE_BINARY_DIR}/evidence/rf1-option-correspondence.md")
set_tests_properties(doki_option_coverage PROPERTIES
    LABELS "qa;launcher;unit;contract" TIMEOUT 30)
