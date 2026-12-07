cmake_minimum_required(VERSION 3.25)

foreach(required IN ITEMS CHECK_EXE RUNTIME_EXE ROM_FILE TAKE_FILE BROKEN_TAKE_FILE TEST_ROOT)
    if(NOT DEFINED ${required})
        message(FATAL_ERROR "${required} is required for the Tessera replay test")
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

file(TO_CMAKE_PATH "${ROM_FILE}" ROM_FILE_TOML)
set(MANIFEST "${TEST_ROOT}/launch.toml")
file(WRITE "${MANIFEST}"
    "format = 1\n"
    "id = \"md004-tessera\"\n"
    "created = \"2026-12-04T00:00:00Z\"\n"
    "play_version = \"0.1.0\"\n"
    "rom = \"${ROM_FILE_TOML}\"\n")

set(REFERENCE "${TEST_ROOT}/reference.toml")
file(WRITE "${REFERENCE}" [=[
schema_version = 1
schema_minor = 0
kind = "reference"
baseline_id = "md004-tessera"
execution_reference_id = "md004-tessera-execution"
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
evidence_id = "md004-tessera-manifest"
available = true
value = "md004-tessera"
]=])

execute_process(
    COMMAND "${CHECK_EXE}" check
        --runtime "${RUNTIME_EXE}"
        --provider tessera
        --rom "${ROM_FILE}"
        --reference "${REFERENCE}"
        --take "${TAKE_FILE}"
        --output "${TEST_ROOT}/evidence"
        --request-id "md004-tessera-take-request"
        --language es
    RESULT_VARIABLE result
    OUTPUT_VARIABLE output
    ERROR_VARIABLE errors
    TIMEOUT 45)

if(NOT result EQUAL 0)
    message(FATAL_ERROR
        "Tessera take replay returned ${result}, expected 0\n"
        "stdout:\n${output}\nstderr:\n${errors}")
endif()

set(report "${output}${errors}")
foreach(expected IN ITEMS
        "provider=tessera"
        "family=tessera"
        "recording_frames=12"
        "inputs_consumed=12"
        "fact_integrity_complete=true"
        "runtime_data_isolated=true"
        "status=replay_evidence_reopened"
        "outcome=complete"
        "diagnostic=replay_evidence_complete")
    string(FIND "${report}" "${expected}" found)
    if(found EQUAL -1)
        message(FATAL_ERROR "Tessera take replay omitted ${expected}:\n${report}")
    endif()
endforeach()

file(READ "${TEST_ROOT}/evidence/request-ledger.toml" ledger)
foreach(expected IN ITEMS
        "playback_result = 'natural_end'"
        "evidence_result = 'complete'")
    string(FIND "${ledger}" "${expected}" found)
    if(found EQUAL -1)
        message(FATAL_ERROR "Tessera take ledger omitted ${expected}:\n${ledger}")
    endif()
endforeach()

file(GLOB fact_fragments "${TEST_ROOT}/evidence/runs/*/fragments/*.aqf")
file(GLOB pcm_blocks "${TEST_ROOT}/evidence/runs/*/audio/*.aqp")
list(LENGTH fact_fragments fact_fragment_count)
list(LENGTH pcm_blocks pcm_block_count)
if(fact_fragment_count LESS 1 OR pcm_block_count LESS 1)
    message(FATAL_ERROR
        "Tessera take evidence missing artifacts: facts=${fact_fragment_count}, pcm=${pcm_block_count}")
endif()

execute_process(
    COMMAND "${CHECK_EXE}" check
        --runtime "${RUNTIME_EXE}"
        --provider tessera
        --rom "${ROM_FILE}"
        --reference "${REFERENCE}"
        --take "${BROKEN_TAKE_FILE}"
        --output "${TEST_ROOT}/broken-evidence"
        --request-id "md004-tessera-broken-take-request"
        --language es
    RESULT_VARIABLE broken_result
    OUTPUT_VARIABLE broken_output
    ERROR_VARIABLE broken_errors
    TIMEOUT 45)

if(broken_result EQUAL 0)
    message(FATAL_ERROR
        "Tessera broken-state take unexpectedly succeeded:\n${broken_output}\n${broken_errors}")
endif()

file(READ "${USER_APPDATA}/Ayther/saves/user-marker.sav" user_save)
if(NOT user_save STREQUAL "ordinary-user-save" OR EXISTS "${USER_APPDATA}/Ayther/runtime")
    message(FATAL_ERROR "Tessera replay touched ordinary user data: marker=${user_save}")
endif()

message(STATUS "Tessera take integration passed (facts=${fact_fragment_count}, pcm=${pcm_block_count})")
