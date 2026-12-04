cmake_minimum_required(VERSION 3.25)

# T-REN-1 (MD-120, RF-1.6): fail if any legacy identifier appears outside the documented,
# location-specific exceptions.
if(NOT DEFINED RUNTIME_SOURCE_DIR)
    message(FATAL_ERROR "RUNTIME_SOURCE_DIR is required")
endif()

file(GLOB_RECURSE source_files
    "${RUNTIME_SOURCE_DIR}/CMakeLists.txt"
    "${RUNTIME_SOURCE_DIR}/CMakePresets.json"
    "${RUNTIME_SOURCE_DIR}/.github/*.yml"
    "${RUNTIME_SOURCE_DIR}/cmake/*.cmake"
    "${RUNTIME_SOURCE_DIR}/src/*"
    "${RUNTIME_SOURCE_DIR}/tools/minos/*"
    "${RUNTIME_SOURCE_DIR}/tools/doki/*"
    "${RUNTIME_SOURCE_DIR}/tests/CMakeLists.txt"
    "${RUNTIME_SOURCE_DIR}/tests/*.cmake"
    "${RUNTIME_SOURCE_DIR}/tests/*.ps1"
    "${RUNTIME_SOURCE_DIR}/tests/minos/*"
    "${RUNTIME_SOURCE_DIR}/tests/doki/*"
)

function(is_excepted rel_path token out_var)
    set(${out_var} FALSE PARENT_SCOPE)
    # Documentation pending MD-601.
    if(rel_path MATCHES "README\\.md$" OR rel_path STREQUAL "tests/qa_docs_contract_test.cmake")
        set(${out_var} TRUE PARENT_SCOPE)
        return()
    endif()
    # Frozen v1->v2 table and rename verification tests (MD-107, MD-108, MD-110, MD-120).
    if(token STREQUAL "\"audio_qa" AND (
       rel_path STREQUAL "tools/minos/code_rename_table.cpp" OR
       rel_path STREQUAL "tests/minos/code_rename_table_test.cpp" OR
       rel_path STREQUAL "tests/minos/t_ren_3_prefix_test.cmake" OR
       rel_path STREQUAL "tests/minos/check_runner_integration_test.cpp" OR
       rel_path STREQUAL "tests/minos/t_ren_1_residual_names_test.cmake"))
        set(${out_var} TRUE PARENT_SCOPE)
        return()
    endif()
    # Test self-reference.
    if(rel_path STREQUAL "tests/minos/t_ren_1_residual_names_test.cmake")
        set(${out_var} TRUE PARENT_SCOPE)
        return()
    endif()
endfunction()

set(forbidden_tokens
    "AYTHER_RUNTIME_AUDIO_QA"
    "ayther::audio_qa"
    "ayther::replay_qa_launcher"
    "tests/audio_qa"
    "tests/replay_qa_launcher"
    "\"audio_qa"
)

set(violations "")
foreach(abs_file IN LISTS source_files)
    file(RELATIVE_PATH rel_path "${RUNTIME_SOURCE_DIR}" "${abs_file}")
    file(READ "${abs_file}" content)
    foreach(token IN LISTS forbidden_tokens)
        string(FIND "${content}" "${token}" pos)
        if(NOT pos EQUAL -1)
            is_excepted("${rel_path}" "${token}" excepted)
            if(NOT excepted)
                string(APPEND violations "  ${rel_path}: contains '${token}'\n")
            endif()
        endif()
    endforeach()
endforeach()

if(NOT violations STREQUAL "")
    message(FATAL_ERROR "T-REN-1 found unexcepted legacy references:\n${violations}")
endif()
