cmake_minimum_required(VERSION 3.25)

# T-REN-3 (MD-108, RF-1.2, RNF-6): run `minos check` with the synthetic core
# (success and rejection) and confirm neither stdout nor stderr contains `audio_qa`.
foreach(required IN ITEMS CHECK_EXE RUNTIME_EXE CORE_DLL NON_CORE_DLL ROM_FILE TAKE_FILE
                          TEST_ROOT)
    if(NOT DEFINED ${required})
        message(FATAL_ERROR "${required} is required")
    endif()
    if(NOT "${required}" STREQUAL "TEST_ROOT" AND NOT EXISTS "${${required}}")
        message(FATAL_ERROR "${required} does not exist: ${${required}}")
    endif()
endforeach()

file(REMOVE_RECURSE "${TEST_ROOT}")
file(MAKE_DIRECTORY "${TEST_ROOT}")
set(ENV{APPDATA} "${TEST_ROOT}/user-appdata")

function(run_and_check expected_code label)
    execute_process(
        COMMAND "${CHECK_EXE}" ${ARGN}
        RESULT_VARIABLE code
        OUTPUT_VARIABLE stdout_text
        ERROR_VARIABLE stderr_text
        TIMEOUT 60)
    if(NOT code EQUAL expected_code)
        message(FATAL_ERROR "${label}: exited ${code}, expected ${expected_code}\nstdout:\n${stdout_text}\nstderr:\n${stderr_text}")
    endif()
    if(stdout_text MATCHES "audio_qa")
        message(FATAL_ERROR "${label}: stdout still contains 'audio_qa':\n${stdout_text}")
    endif()
    if(stderr_text MATCHES "audio_qa")
        message(FATAL_ERROR "${label}: stderr still contains 'audio_qa':\n${stderr_text}")
    endif()
    set(last_stdout "${stdout_text}" PARENT_SCOPE)
    set(last_stderr "${stderr_text}" PARENT_SCOPE)
endfunction()

# 1. Success case with synthetic core and take
run_and_check(0 "t-ren-3-success"
    check --runtime "${RUNTIME_EXE}" --core "${CORE_DLL}" --rom "${ROM_FILE}"
    --take "${TAKE_FILE}" --output "${TEST_ROOT}/success" --language en)
if(NOT last_stderr MATCHES "minos_summary: exit_code=0")
    message(FATAL_ERROR "t-ren-3-success missing minos_summary:\n${last_stderr}")
endif()

# 2. Rejection case (non-core DLL, preflight rejection exits with 5)
run_and_check(5 "t-ren-3-reject"
    check --runtime "${RUNTIME_EXE}" --core "${NON_CORE_DLL}" --rom "${ROM_FILE}"
    --take "${TAKE_FILE}" --output "${TEST_ROOT}/reject" --language en)
if(NOT last_stderr MATCHES "minos_error:")
    message(FATAL_ERROR "t-ren-3-reject missing minos_error:\n${last_stderr}")
endif()
