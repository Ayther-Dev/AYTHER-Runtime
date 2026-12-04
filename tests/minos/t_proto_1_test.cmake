cmake_minimum_required(VERSION 3.25)

# T-PROTO-1 (MD-113, RF-1.4): Minos rejects a simulated Runtime that only offers 1.1
# with `runtime_protocol_incompatible: --runtime`, naming expected=2.0 and found=1.1.
foreach(required IN ITEMS CHECK_EXE MOCK_RUNTIME_EXE TEST_ROOT)
    if(NOT DEFINED ${required})
        message(FATAL_ERROR "${required} is required")
    endif()
endforeach()

file(REMOVE_RECURSE "${TEST_ROOT}")
file(MAKE_DIRECTORY "${TEST_ROOT}")
file(WRITE "${TEST_ROOT}/dummy.rom" "rom")
file(WRITE "${TEST_ROOT}/dummy.dll" "dll")
file(WRITE "${TEST_ROOT}/dummy.arp" "arp")

execute_process(
    COMMAND "${CHECK_EXE}" check
        --runtime "${MOCK_RUNTIME_EXE}"
        --core "${TEST_ROOT}/dummy.dll"
        --rom "${TEST_ROOT}/dummy.rom"
        --take "${TEST_ROOT}/dummy.arp"
        --output "${TEST_ROOT}/out"
        --language en
    RESULT_VARIABLE code
    OUTPUT_VARIABLE stdout_text
    ERROR_VARIABLE stderr_text
    TIMEOUT 30)

if(NOT code EQUAL 5)
    message(FATAL_ERROR "T-PROTO-1: expected exit 5, got ${code}\n${stdout_text}\n${stderr_text}")
endif()

set(combined "${stdout_text}${stderr_text}")
if(NOT combined MATCHES "minos_error: runtime_protocol_incompatible: --runtime")
    message(FATAL_ERROR "T-PROTO-1: missing runtime_protocol_incompatible:\n${combined}")
endif()
if(NOT combined MATCHES "minos_diagnostic: runtime_protocol_incompatible expected=2\\.0 found=1\\.1")
    message(FATAL_ERROR "T-PROTO-1: missing expected/found diagnostic:\n${combined}")
endif()
if(EXISTS "${TEST_ROOT}/out")
    message(FATAL_ERROR "T-PROTO-1: rejected request created output directory")
endif()
