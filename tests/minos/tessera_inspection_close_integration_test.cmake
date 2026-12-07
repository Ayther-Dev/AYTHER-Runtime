cmake_minimum_required(VERSION 3.25)

foreach(required IN ITEMS CHECK_EXE RUNTIME_EXE ROM_FILE TAKE_FILE TEST_ROOT)
    if(NOT DEFINED ${required})
        message(FATAL_ERROR "${required} is required for the Tessera inspection/close test")
    endif()
    if(NOT "${required}" STREQUAL "TEST_ROOT" AND NOT EXISTS "${${required}}")
        message(FATAL_ERROR "${required} does not exist: ${${required}}")
    endif()
endforeach()

file(REMOVE_RECURSE "${TEST_ROOT}")
file(MAKE_DIRECTORY "${TEST_ROOT}")
set(USER_APPDATA "${TEST_ROOT}/user-appdata")
file(MAKE_DIRECTORY "${USER_APPDATA}/Ayther/saves")
file(WRITE "${USER_APPDATA}/Ayther/saves/user-marker.sav" "ordinary-user-save")
set(ENV{APPDATA} "${USER_APPDATA}")

set(REFERENCE "${TEST_ROOT}/reference.toml")
file(WRITE "${REFERENCE}" [=[
schema_version = 1
schema_minor = 0
kind = "reference"
baseline_id = "md004-tessera-t-int-3"
execution_reference_id = "md004-tessera-t-int-3-exec"
role = "initial"
materials = []
conditions = []
declared_differences = []

[engine.artifact]
origin = "unknown"
evidence_id = ""
available = false
[engine.release]
origin = "unknown"
evidence_id = ""
available = false
[engine.commit]
origin = "unknown"
evidence_id = ""
available = false
[engine.variant]
origin = "unknown"
evidence_id = ""
available = false
[engine.abi]
origin = "unknown"
evidence_id = ""
available = false

[runtime.artifact]
origin = "unknown"
evidence_id = ""
available = false
[runtime.release]
origin = "unknown"
evidence_id = ""
available = false
[runtime.commit]
origin = "unknown"
evidence_id = ""
available = false
[runtime.variant]
origin = "unknown"
evidence_id = ""
available = false
[runtime.abi]
origin = "unknown"
evidence_id = ""
available = false

[conditions_manifest_id]
origin = "artifact_manifest"
evidence_id = "md004-tessera-t-int-3-manifest"
available = true
value = "md004-tessera-t-int-3"
]=])

# 1. --at-end close with Tessera (headless CI).
execute_process(
    COMMAND "${CHECK_EXE}" check
        --runtime "${RUNTIME_EXE}"
        --provider tessera
        --rom "${ROM_FILE}"
        --reference "${REFERENCE}"
        --take "${TAKE_FILE}"
        --at-end close
        --output "${TEST_ROOT}/at-end-close"
        --request-id "md004-tessera-at-end-close"
        --language es
    RESULT_VARIABLE res_close
    OUTPUT_VARIABLE out_close
    ERROR_VARIABLE err_close
    TIMEOUT 45)
if(NOT res_close EQUAL 0)
    message(FATAL_ERROR "Tessera --at-end close failed (${res_close}):\n${out_close}\n${err_close}")
endif()
set(rep_close "${out_close}${err_close}")
foreach(expected IN ITEMS
        "provider=tessera"
        "at_end=close"
        "fact_integrity_complete=true"
        "durable_facts="
        "durable_pcm_blocks="
        "outcome=complete"
        "playback=natural_end")
    string(FIND "${rep_close}" "${expected}" found)
    if(found EQUAL -1)
        message(FATAL_ERROR "Tessera --at-end close omitted ${expected}:\n${rep_close}")
    endif()
endforeach()

file(GLOB close_facts "${TEST_ROOT}/at-end-close/runs/*/fragments/*.aqf")
file(GLOB close_pcm "${TEST_ROOT}/at-end-close/runs/*/audio/*.aqp")
list(LENGTH close_facts close_fact_count)
list(LENGTH close_pcm close_pcm_count)
if(close_fact_count LESS 1 OR close_pcm_count LESS 1)
    message(FATAL_ERROR
        "Tessera --at-end close missing facts/PCM: facts=${close_fact_count}, pcm=${close_pcm_count}")
endif()

# 2. --at-end inspect with Tessera (headless CI).
execute_process(
    COMMAND "${CHECK_EXE}" check
        --runtime "${RUNTIME_EXE}"
        --provider tessera
        --rom "${ROM_FILE}"
        --reference "${REFERENCE}"
        --take "${TAKE_FILE}"
        --at-end inspect
        --output "${TEST_ROOT}/at-end-inspect"
        --request-id "md004-tessera-at-end-inspect"
        --language es
    RESULT_VARIABLE res_inspect
    OUTPUT_VARIABLE out_inspect
    ERROR_VARIABLE err_inspect
    TIMEOUT 45)
if(NOT res_inspect EQUAL 0)
    message(FATAL_ERROR
        "Tessera --at-end inspect failed (${res_inspect}):\n${out_inspect}\n${err_inspect}")
endif()
set(rep_inspect "${out_inspect}${err_inspect}")
foreach(expected IN ITEMS
        "provider=tessera"
        "at_end=inspect"
        "fact_integrity_complete=true"
        "outcome=complete"
        "playback=natural_end")
    string(FIND "${rep_inspect}" "${expected}" found)
    if(found EQUAL -1)
        message(FATAL_ERROR "Tessera --at-end inspect omitted ${expected}:\n${rep_inspect}")
    endif()
endforeach()

message(STATUS "Tessera inspection and close-at-end integration (T-INT-3 headless) passed")
