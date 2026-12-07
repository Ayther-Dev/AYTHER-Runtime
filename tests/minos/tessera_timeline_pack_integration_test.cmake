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

# 4. T-SEL-3: timeline 2.0 with missing gpgx state + valid tessera state succeeds on Tessera.
get_filename_component(FIXTURE_DIR "${ROM_FILE}" DIRECTORY)
set(TIMELINE_V2_SEL "${TEST_ROOT}/timeline-v2-sel.toml")
file(WRITE "${TIMELINE_V2_SEL}"
    "timeline 2.0\n"
    "start state gpgx non-existent-gpgx-state.sav\n"
    "start state tessera \"${FIXTURE_DIR}/md004-tessera.state\"\n"
    "wait 4f\n")
execute_process(
    COMMAND "${CHECK_EXE}" check
        --runtime "${RUNTIME_EXE}"
        --provider tessera
        --rom "${ROM_FILE}"
        --reference "${REFERENCE}"
        --timeline "${TIMELINE_V2_SEL}"
        --output "${TEST_ROOT}/timeline-v2-sel"
        --request-id "md004-tessera-t-sel-3"
        --language es
    RESULT_VARIABLE res_sel
    OUTPUT_VARIABLE out_sel
    ERROR_VARIABLE err_sel
    TIMEOUT 45)
if(NOT res_sel EQUAL 0)
    message(FATAL_ERROR "T-SEL-3 Tessera timeline 2.0 failed (${res_sel}):\n${out_sel}\n${err_sel}")
endif()

# 5. T-SEL-2: timeline 2.0 with no matching state for Tessera fails with timeline_state_missing_for_core.
set(TIMELINE_V2_MISS "${TEST_ROOT}/timeline-v2-miss.toml")
file(WRITE "${TIMELINE_V2_MISS}"
    "timeline 2.0\n"
    "start state gpgx non-existent-gpgx-state.sav\n"
    "wait 4f\n")
execute_process(
    COMMAND "${CHECK_EXE}" check
        --runtime "${RUNTIME_EXE}"
        --provider tessera
        --rom "${ROM_FILE}"
        --reference "${REFERENCE}"
        --timeline "${TIMELINE_V2_MISS}"
        --output "${TEST_ROOT}/timeline-v2-miss"
        --request-id "md004-tessera-t-sel-2"
        --language es
    RESULT_VARIABLE res_miss
    OUTPUT_VARIABLE out_miss
    ERROR_VARIABLE err_miss
    TIMEOUT 45)
set(rep_miss "${out_miss}${err_miss}")
if(res_miss EQUAL 0 OR NOT rep_miss MATCHES "timeline_state_missing_for_core" OR
   NOT rep_miss MATCHES "family=tessera")
    message(FATAL_ERROR "T-SEL-2 did not report timeline_state_missing_for_core:\n${rep_miss}")
endif()

# 6. T-STATE-1: real Engine+Tessera checkpoint wrapped in AYTHSTAT v2 restores cleanly.
get_filename_component(FIXTURE_DIR "${TIMELINE_STATE}" DIRECTORY)
set(TIMELINE_WRAPPED "${FIXTURE_DIR}/md004-timeline-state-wrapped.toml")
if(NOT EXISTS "${TIMELINE_WRAPPED}")
    message(FATAL_ERROR "Missing wrapped timeline fixture: ${TIMELINE_WRAPPED}")
endif()
execute_process(
    COMMAND "${CHECK_EXE}" check
        --runtime "${RUNTIME_EXE}"
        --provider tessera
        --rom "${ROM_FILE}"
        --reference "${REFERENCE}"
        --timeline "${TIMELINE_WRAPPED}"
        --output "${TEST_ROOT}/timeline-state-wrapped"
        --request-id "md004-tessera-t-state-1-wrapped"
        --language es
    RESULT_VARIABLE res_wrap
    OUTPUT_VARIABLE out_wrap
    ERROR_VARIABLE err_wrap
    TIMEOUT 45)
if(NOT res_wrap EQUAL 0)
    message(FATAL_ERROR "T-STATE-1 wrapped AYTHSTAT v2 timeline failed (${res_wrap}):\n${out_wrap}\n${err_wrap}")
endif()

# T-SEL-5: request-summary.toml records state_selector, state_family, and core_identity.
file(GLOB WRAP_SUMMARIES "${TEST_ROOT}/timeline-state-wrapped/requests/*/request-summary.toml")
list(LENGTH WRAP_SUMMARIES wrap_summary_count)
if(NOT wrap_summary_count EQUAL 1)
    message(FATAL_ERROR "T-SEL-5 expected 1 request-summary.toml, found ${wrap_summary_count}")
endif()
list(GET WRAP_SUMMARIES 0 WRAP_SUMMARY_FILE)
file(READ "${WRAP_SUMMARY_FILE}" wrap_summary_text)
foreach(expected IN ITEMS
        "state_selector = 'tessera'"
        "state_family = 'tessera'"
        "core_identity = 'tessera:tessera'")
    string(FIND "${wrap_summary_text}" "${expected}" found_sel5)
    if(found_sel5 EQUAL -1)
        # Try double quotes in case toml++ formats with double quotes
        string(REPLACE "'" "\"" expected_dq "${expected}")
        string(FIND "${wrap_summary_text}" "${expected_dq}" found_sel5_dq)
        if(found_sel5_dq EQUAL -1)
            message(FATAL_ERROR "T-SEL-5 missing ${expected} in ${WRAP_SUMMARY_FILE}:\n${wrap_summary_text}")
        endif()
    endif()
endforeach()

# 7. T-STATE-7: raw libretro state on Tessera fails preflight with timeline_state_core_mismatch.
set(RAW_STATE_FILE "${TEST_ROOT}/raw-libretro.state")
file(WRITE "${RAW_STATE_FILE}" "RAW_LIBRETRO_BYTES_NOT_TESSERA")
set(TIMELINE_RAW_MISMATCH "${TEST_ROOT}/timeline-raw-mismatch.toml")
file(WRITE "${TIMELINE_RAW_MISMATCH}"
    "timeline 2.0\n"
    "start state tessera \"${RAW_STATE_FILE}\"\n"
    "wait 4f\n")
execute_process(
    COMMAND "${CHECK_EXE}" check
        --runtime "${RUNTIME_EXE}"
        --provider tessera
        --rom "${ROM_FILE}"
        --reference "${REFERENCE}"
        --timeline "${TIMELINE_RAW_MISMATCH}"
        --output "${TEST_ROOT}/timeline-raw-mismatch"
        --request-id "md004-tessera-t-state-7"
        --language es
    RESULT_VARIABLE res_raw_mis
    OUTPUT_VARIABLE out_raw_mis
    ERROR_VARIABLE err_raw_mis
    TIMEOUT 45)
set(rep_raw_mis "${out_raw_mis}${err_raw_mis}")
if(res_raw_mis EQUAL 0 OR NOT rep_raw_mis MATCHES "timeline_state_core_mismatch")
    message(FATAL_ERROR "T-STATE-7 did not report timeline_state_core_mismatch:\n${rep_raw_mis}")
endif()

# 8. T-TAKE-2: take with gpgx provenance on Tessera fails with take_state_core_mismatch: --take[0].
set(TAKE_GPGX_PROV "${FIXTURE_DIR}/md004-gpgx-provenance.arp")
execute_process(
    COMMAND "${CHECK_EXE}" check
        --runtime "${RUNTIME_EXE}"
        --provider tessera
        --rom "${ROM_FILE}"
        --reference "${REFERENCE}"
        --take "${TAKE_GPGX_PROV}"
        --output "${TEST_ROOT}/take-gpgx-prov"
        --request-id "md004-tessera-t-take-2-prov"
        --language es
    RESULT_VARIABLE res_take_prov
    OUTPUT_VARIABLE out_take_prov
    ERROR_VARIABLE err_take_prov
    TIMEOUT 45)
set(rep_take_prov "${out_take_prov}${err_take_prov}")
if(res_take_prov EQUAL 0 OR NOT rep_take_prov MATCHES "take_state_core_mismatch" OR
   NOT rep_take_prov MATCHES "--take\\[0\\]")
    message(FATAL_ERROR "T-TAKE-2 did not report take_state_core_mismatch on --take[0]:\n${rep_take_prov}")
endif()

# 9. T-TAKE-2: take with damaged TSCHK001 checkpoint fails with take_state_version_unsupported.
set(TAKE_BAD_CHK "${FIXTURE_DIR}/md004-tessera-corrupt-state.arp")
execute_process(
    COMMAND "${CHECK_EXE}" check
        --runtime "${RUNTIME_EXE}"
        --provider tessera
        --rom "${ROM_FILE}"
        --reference "${REFERENCE}"
        --take "${TAKE_BAD_CHK}"
        --output "${TEST_ROOT}/take-bad-chk"
        --request-id "md004-tessera-t-take-2-chk"
        --language es
    RESULT_VARIABLE res_take_chk
    OUTPUT_VARIABLE out_take_chk
    ERROR_VARIABLE err_take_chk
    TIMEOUT 45)
set(rep_take_chk "${out_take_chk}${err_take_chk}")
if(res_take_chk EQUAL 0 OR NOT rep_take_chk MATCHES "take_state_version_unsupported" OR
   NOT rep_take_chk MATCHES "--take\\[0\\]")
    message(FATAL_ERROR "T-TAKE-2 did not report take_state_version_unsupported on --take[0]:\n${rep_take_chk}")
endif()

# 10. F5 (--compare) end-to-end: dual-side execution, comparison-report.toml, summary link, and minos_compare output.
execute_process(
    COMMAND "${CHECK_EXE}" check
        --compare
        --runtime "${RUNTIME_EXE}"
        --provider tessera
        --b-provider tessera
        --b-core-option region=ntsc
        --rom "${ROM_FILE}"
        --reference "${REFERENCE}"
        --timeline "${TIMELINE_POWERON}"
        --output "${TEST_ROOT}/compare-poweron"
        --request-id "md520-tessera-compare"
        --language es
    RESULT_VARIABLE res_cmp
    OUTPUT_VARIABLE out_cmp
    ERROR_VARIABLE err_cmp
    TIMEOUT 60)
set(rep_cmp "${out_cmp}${err_cmp}")
if(NOT res_cmp EQUAL 0)
    message(FATAL_ERROR "F5 compare run failed (${res_cmp}):\n${rep_cmp}")
endif()
foreach(expected IN ITEMS
        "side=a"
        "side=b"
        "minos_compare position=0 verdict="
        "minos_compare request verdict=")
    string(FIND "${rep_cmp}" "${expected}" found)
    if(found EQUAL -1)
        message(FATAL_ERROR "F5 compare run omitted ${expected}:\n${rep_cmp}")
    endif()
endforeach()
file(GLOB cmp_reports "${TEST_ROOT}/compare-poweron/requests/*/comparison-report.toml")
list(LENGTH cmp_reports cmp_report_count)
if(NOT cmp_report_count EQUAL 1)
    message(FATAL_ERROR "Expected 1 comparison-report.toml, found ${cmp_report_count}")
endif()
file(GLOB cmp_summaries "${TEST_ROOT}/compare-poweron/requests/*/request-summary.toml")
list(LENGTH cmp_summaries cmp_summary_count)
if(NOT cmp_summary_count EQUAL 1)
    message(FATAL_ERROR "Expected 1 request-summary.toml, found ${cmp_summary_count}")
endif()
list(GET cmp_summaries 0 cmp_summary_file)
file(READ "${cmp_summary_file}" cmp_summary_text)
if(NOT cmp_summary_text MATCHES "\\[comparison\\]" OR NOT cmp_summary_text MATCHES "report_sha256")
    message(FATAL_ERROR "request-summary.toml missing [comparison] link:\n${cmp_summary_text}")
endif()

# 11. MD-521 (T-EQ-1): side `b` frame-digests.bin matches single-core execution with same config.
file(GLOB single_digests "${TEST_ROOT}/timeline-poweron/runs/*/frame-digests.bin")
file(GLOB side_b_digests "${TEST_ROOT}/compare-poweron/runs/*-b/frame-digests.bin")
list(LENGTH single_digests single_dig_cnt)
list(LENGTH side_b_digests side_b_dig_cnt)
if(NOT single_dig_cnt EQUAL 1 OR NOT side_b_dig_cnt EQUAL 1)
    message(FATAL_ERROR "T-EQ-1 expected 1 frame-digests.bin per side (single=${single_dig_cnt}, b=${side_b_dig_cnt})")
endif()
list(GET single_digests 0 single_dig_file)
list(GET side_b_digests 0 side_b_dig_file)
file(SHA256 "${single_dig_file}" single_dig_sha)
file(SHA256 "${side_b_dig_file}" side_b_dig_sha)
if(NOT single_dig_sha STREQUAL side_b_dig_sha)
    message(FATAL_ERROR "T-EQ-1: side b frame-digests.bin (${side_b_dig_sha}) != single-core (${single_dig_sha})")
endif()

# 12. MD-522 (T-CMP-1): libretro synthetic core vs Tessera on MD-004 ROM.
execute_process(
    COMMAND "${CHECK_EXE}" check
        --compare
        --runtime "${RUNTIME_EXE}"
        --provider libretro
        --core "${CORE_DLL}"
        --b-provider tessera
        --rom "${ROM_FILE}"
        --reference "${REFERENCE}"
        --timeline "${TIMELINE_POWERON}"
        --output "${TEST_ROOT}/compare-cmp1-a"
        --request-id "md522-t-cmp-1"
        --language es
    RESULT_VARIABLE res_cmp1
    OUTPUT_VARIABLE out_cmp1
    ERROR_VARIABLE err_cmp1
    TIMEOUT 60)
set(rep_cmp1 "${out_cmp1}${err_cmp1}")
if(NOT (res_cmp1 EQUAL 0 OR res_cmp1 EQUAL 6))
    message(FATAL_ERROR "T-CMP-1 failed unexpectedly (${res_cmp1}):\n${rep_cmp1}")
endif()
if(NOT rep_cmp1 MATCHES "minos_compare request verdict=")
    message(FATAL_ERROR "T-CMP-1 missing minos_compare request verdict:\n${rep_cmp1}")
endif()

# 13. MD-523 (T-DET-1): repeating T-CMP-1 yields identical minos_compare lines.
execute_process(
    COMMAND "${CHECK_EXE}" check
        --compare
        --runtime "${RUNTIME_EXE}"
        --provider libretro
        --core "${CORE_DLL}"
        --b-provider tessera
        --rom "${ROM_FILE}"
        --reference "${REFERENCE}"
        --timeline "${TIMELINE_POWERON}"
        --output "${TEST_ROOT}/compare-cmp1-b"
        --request-id "md523-t-det-1"
        --language es
    RESULT_VARIABLE res_det1
    OUTPUT_VARIABLE out_det1
    ERROR_VARIABLE err_det1
    TIMEOUT 60)
set(rep_det1 "${out_det1}${err_det1}")
if(NOT res_det1 EQUAL res_cmp1)
    message(FATAL_ERROR "T-DET-1 exit code mismatch (${res_det1} vs ${res_cmp1})")
endif()
string(REGEX MATCH "minos_compare request verdict=[^\r\n]+" req_line_1 "${rep_cmp1}")
string(REGEX MATCH "minos_compare request verdict=[^\r\n]+" req_line_2 "${rep_det1}")
if(NOT req_line_1 STREQUAL req_line_2)
    message(FATAL_ERROR "T-DET-1 minos_compare mismatch:\n1: ${req_line_1}\n2: ${req_line_2}")
endif()

# 14. MD-522 (T-CMP-2): libretro vs libretro with distinct core option.
execute_process(
    COMMAND "${CHECK_EXE}" check
        --compare
        --runtime "${RUNTIME_EXE}"
        --provider libretro
        --core "${CORE_DLL}"
        --b-provider libretro
        --b-core "${CORE_DLL}"
        --b-core-option region=ntsc
        --rom "${ROM_FILE}"
        --reference "${REFERENCE}"
        --timeline "${TIMELINE_POWERON}"
        --output "${TEST_ROOT}/compare-cmp2"
        --request-id "md522-t-cmp-2"
        --language es
    RESULT_VARIABLE res_cmp2
    OUTPUT_VARIABLE out_cmp2
    ERROR_VARIABLE err_cmp2
    TIMEOUT 60)
set(rep_cmp2 "${out_cmp2}${err_cmp2}")
if(NOT res_cmp2 EQUAL 0 OR NOT rep_cmp2 MATCHES "minos_compare request verdict=equivalent ")
    message(FATAL_ERROR "T-CMP-2 failed (${res_cmp2}):\n${rep_cmp2}")
endif()

message(STATUS "Tessera timeline + HD pack integration (T-INT-2, T-SEL-2, T-SEL-3, T-STATE-1, T-STATE-7, T-TAKE-2, T-EQ-1, T-CMP-1, T-CMP-2, T-DET-1) passed")
