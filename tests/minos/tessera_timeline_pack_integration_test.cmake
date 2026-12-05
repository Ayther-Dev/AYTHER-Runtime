cmake_minimum_required(VERSION 3.25)

foreach(required IN ITEMS CHECK_EXE RUNTIME_EXE ROM_FILE TAKE_FILE PACK_FILE TRUST_REGISTRY
                          TIMELINE_POWERON TIMELINE_STATE TEST_ROOT)
    if(NOT DEFINED ${required})
        message(FATAL_ERROR "${required} is required for the Tessera timeline/pack test")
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
baseline_id = "md004-tessera-t-int-2"
execution_reference_id = "md004-tessera-t-int-2-exec"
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
evidence_id = "md004-tessera-t-int-2-manifest"
available = true
value = "md004-tessera-t-int-2"
]=])

# 1. Power-on pad timeline with Tessera.
execute_process(
    COMMAND "${CHECK_EXE}" check
        --runtime "${RUNTIME_EXE}"
        --provider tessera
        --rom "${ROM_FILE}"
        --reference "${REFERENCE}"
        --timeline "${TIMELINE_POWERON}"
        --output "${TEST_ROOT}/timeline-poweron"
        --request-id "md004-tessera-timeline-poweron"
        --language es
    RESULT_VARIABLE res_po
    OUTPUT_VARIABLE out_po
    ERROR_VARIABLE err_po
    TIMEOUT 45)
if(NOT res_po EQUAL 0)
    message(FATAL_ERROR "Tessera power_on timeline failed (${res_po}):\n${out_po}\n${err_po}")
endif()
set(rep_po "${out_po}${err_po}")
foreach(expected IN ITEMS
        "provider=tessera"
        "material=timeline"
        "fact_integrity_complete=true"
        "outcome=complete")
    string(FIND "${rep_po}" "${expected}" found)
    if(found EQUAL -1)
        message(FATAL_ERROR "Tessera power_on timeline omitted ${expected}:\n${rep_po}")
    endif()
endforeach()

# 2. State-start pad timeline with Tessera.
execute_process(
    COMMAND "${CHECK_EXE}" check
        --runtime "${RUNTIME_EXE}"
        --provider tessera
        --rom "${ROM_FILE}"
        --reference "${REFERENCE}"
        --timeline "${TIMELINE_STATE}"
        --output "${TEST_ROOT}/timeline-state"
        --request-id "md004-tessera-timeline-state"
        --language es
    RESULT_VARIABLE res_st
    OUTPUT_VARIABLE out_st
    ERROR_VARIABLE err_st
    TIMEOUT 45)
if(NOT res_st EQUAL 0)
    message(FATAL_ERROR "Tessera state timeline failed (${res_st}):\n${out_st}\n${err_st}")
endif()
set(rep_st "${out_st}${err_st}")
foreach(expected IN ITEMS
        "provider=tessera"
        "material=timeline"
        "fact_integrity_complete=true"
        "outcome=complete")
    string(FIND "${rep_st}" "${expected}" found)
    if(found EQUAL -1)
        message(FATAL_ERROR "Tessera state timeline omitted ${expected}:\n${rep_st}")
    endif()
endforeach()

# 3. Signed HD pack with Tessera (hd vs original).
execute_process(
    COMMAND "${CHECK_EXE}" check
        --runtime "${RUNTIME_EXE}"
        --provider tessera
        --rom "${ROM_FILE}"
        --reference "${REFERENCE}"
        --pack "${PACK_FILE}"
        --trust-registry "${TRUST_REGISTRY}"
        --take "${TAKE_FILE}"
        --output "${TEST_ROOT}/pack-hd"
        --request-id "md004-tessera-pack-hd"
        --language es
    RESULT_VARIABLE res_hd
    OUTPUT_VARIABLE out_hd
    ERROR_VARIABLE err_hd
    TIMEOUT 45)
if(NOT res_hd EQUAL 0)
    message(FATAL_ERROR "Tessera HD pack replay failed (${res_hd}):\n${out_hd}\n${err_hd}")
endif()
set(rep_hd "${out_hd}${err_hd}")
foreach(expected IN ITEMS
        "provider=tessera"
        "fact_integrity_complete=true"
        "outcome=complete")
    string(FIND "${rep_hd}" "${expected}" found)
    if(found EQUAL -1)
        message(FATAL_ERROR "Tessera HD pack replay omitted ${expected}:\n${rep_hd}")
    endif()
endforeach()

execute_process(
    COMMAND "${CHECK_EXE}" check
        --runtime "${RUNTIME_EXE}"
        --provider tessera
        --rom "${ROM_FILE}"
        --reference "${REFERENCE}"
        --pack "${PACK_FILE}"
        --pack-mode original
        --trust-registry "${TRUST_REGISTRY}"
        --take "${TAKE_FILE}"
        --output "${TEST_ROOT}/pack-original"
        --request-id "md004-tessera-pack-original"
        --language es
    RESULT_VARIABLE res_orig
    OUTPUT_VARIABLE out_orig
    ERROR_VARIABLE err_orig
    TIMEOUT 45)
if(NOT res_orig EQUAL 0)
    message(FATAL_ERROR "Tessera original pack-mode replay failed (${res_orig}):\n${out_orig}\n${err_orig}")
endif()

message(STATUS "Tessera timeline + HD pack integration (T-INT-2) passed")
