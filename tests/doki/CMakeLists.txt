# Spec 002 (plan §5.14): the pure parts of the launcher, tested without GPU.
function(doki_test name)
    add_executable(doki_${name}_tests ${name}_test.cpp)
    target_link_libraries(doki_${name}_tests PRIVATE doki_model)
    set_target_properties(doki_${name}_tests PROPERTIES
        CXX_EXTENSIONS OFF RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)
    if(WIN32)
        add_custom_command(TARGET doki_${name}_tests POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
                "$<TARGET_RUNTIME_DLLS:doki_${name}_tests>"
                "$<TARGET_FILE_DIR:doki_${name}_tests>"
            COMMAND_EXPAND_LISTS VERBATIM)
    endif()
    add_test(NAME doki_${name} COMMAND doki_${name}_tests ${ARGN})
    set_tests_properties(doki_${name} PROPERTIES
        LABELS "qa;launcher;unit" TIMEOUT 30)
endfunction()

doki_test(launcher_messages)
doki_test(launcher_model)
doki_test(environment_resolver)
doki_test(launcher_runner)
doki_test(launcher_view)
doki_test(serve_client "$<TARGET_FILE:minos>")
# BR-171: regenerates the correspondence with the beta.8 inventory in the build tree.
doki_test(option_coverage
    "${CMAKE_CURRENT_LIST_DIR}/../minos/fixtures/rf1-option-inventory-beta8.toml"
    "${CMAKE_BINARY_DIR}/evidence/rf1-option-correspondence.md")
set_property(TEST doki_option_coverage APPEND PROPERTY LABELS contract)
