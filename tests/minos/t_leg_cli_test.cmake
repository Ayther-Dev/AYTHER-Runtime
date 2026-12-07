cmake_minimum_required(VERSION 3.25)

# MD-117 (RF-1.7): verify `minos audit`, `minos query`, and `minos_wav_export` on the MD-003
# v1 fixture and confirm input SHA-256 hashes do not change.
foreach(required IN ITEMS CHECK_EXE WAV_EXPORT_EXE EVIDENCE_V1_ROOT QUERY_INDEX TEST_ROOT)
    if(NOT DEFINED ${required})
        message(FATAL_ERROR "${required} is required")
    endif()
endforeach()

file(REMOVE_RECURSE "${TEST_ROOT}")
file(MAKE_DIRECTORY "${TEST_ROOT}/wav")

set(RUN_DIR "${EVIDENCE_V1_ROOT}/runs/run-74f561fe78c479d77d060d2374747e64")
set(FACTS_FILE "${RUN_DIR}/fragments/facts-00000000000000000001.aqf")
set(PCM_FILE "${RUN_DIR}/audio/pcm-00000000000000000001.aqp")

file(SHA256 "${FACTS_FILE}" facts_sha_before)
file(SHA256 "${PCM_FILE}" pcm_sha_before)
file(SHA256 "${QUERY_INDEX}" index_sha_before)

# 1. audit on v1 fixture
execute_process(
    COMMAND "${CHECK_EXE}" audit
        --run-directory "${RUN_DIR}"
        --run-id run-74f561fe78c479d77d060d2374747e64
        --expected-assignments 1
        --language en
    RESULT_VARIABLE audit_code
    OUTPUT_VARIABLE audit_out
    ERROR_VARIABLE audit_err)
if(NOT audit_code EQUAL 0)
    message(FATAL_ERROR "audit failed (${audit_code}):\n${audit_out}\n${audit_err}")
endif()
if(NOT audit_out MATCHES "minos_audit: run_id=run-74f561fe78c479d77d060d2374747e64 complete=true fragments=1 facts=135"
   OR NOT audit_out MATCHES "pcm_blocks=1 pcm_bytes=31744"
   OR NOT audit_out MATCHES "query_route_complete=true")
    message(FATAL_ERROR "audit output mismatch:\n${audit_out}")
endif()

# 2. query on v1 index
execute_process(
    COMMAND "${CHECK_EXE}" query
        --index "${QUERY_INDEX}"
        --run-id run-query
        --producer-id detector
        --sequence 1
        --language en
    RESULT_VARIABLE query_code
    OUTPUT_VARIABLE query_out
    ERROR_VARIABLE query_err)
if(NOT query_code EQUAL 0)
    message(FATAL_ERROR "query failed (${query_code}):\n${query_out}\n${query_err}")
endif()
if(NOT query_out MATCHES "minos_query: event=run-query/detector/1 status=found route_count=1")
    message(FATAL_ERROR "query output mismatch:\n${query_out}")
endif()

# 3. minos_wav_export on v1 PCM
execute_process(
    COMMAND "${WAV_EXPORT_EXE}" "${RUN_DIR}/audio" "${TEST_ROOT}/wav"
    RESULT_VARIABLE wav_code
    OUTPUT_VARIABLE wav_out
    ERROR_VARIABLE wav_err)
if(NOT wav_code EQUAL 0)
    message(FATAL_ERROR "minos_wav_export failed (${wav_code}):\n${wav_out}\n${wav_err}")
endif()
file(GLOB wav_files "${TEST_ROOT}/wav/*.wav")
list(LENGTH wav_files wav_count)
if(wav_count EQUAL 0)
    message(FATAL_ERROR "minos_wav_export produced no WAV files")
endif()

# Confirm inputs were not modified
file(SHA256 "${FACTS_FILE}" facts_sha_after)
file(SHA256 "${PCM_FILE}" pcm_sha_after)
file(SHA256 "${QUERY_INDEX}" index_sha_after)
if(NOT facts_sha_before STREQUAL facts_sha_after OR
   NOT pcm_sha_before STREQUAL pcm_sha_after OR
   NOT index_sha_before STREQUAL index_sha_after)
    message(FATAL_ERROR "v1 evidence input SHA-256 changed after read-only operations")
endif()

file(REMOVE_RECURSE "${TEST_ROOT}")
