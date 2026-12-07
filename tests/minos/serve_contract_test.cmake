cmake_minimum_required(VERSION 3.25)

# MD-205 (RF-2.6, RNF-4): `minos serve` handles hello, describe, validate, and out-of-range
# contract version ("9.0") over stdin/stdout without closing the process.
if(NOT DEFINED CHECK_EXE OR NOT DEFINED TEST_ROOT)
    message(FATAL_ERROR "CHECK_EXE and TEST_ROOT are required")
endif()

file(REMOVE_RECURSE "${TEST_ROOT}")
file(MAKE_DIRECTORY "${TEST_ROOT}")

file(WRITE "${TEST_ROOT}/input.jsonl"
    "{\"contract\":\"1.0\",\"op\":\"hello\"}\n"
    "{\"contract\":\"1.0\",\"op\":\"describe\"}\n"
    "{\"contract\":\"9.0\",\"op\":\"hello\"}\n"
    "{\"contract\":\"1.0\",\"op\":\"validate\",\"level\":\"form\",\"token\":17,\"request\":{\"runtime\":[\"C:/qa/ayther_runtime.exe\"],\"rom\":[\"C:/roms/ga.md\"],\"take\":[\"C:/qa/ga.arp\"],\"output\":[\"${TEST_ROOT}/out\"]}}\n"
)

execute_process(
    COMMAND "${CHECK_EXE}" serve
    INPUT_FILE "${TEST_ROOT}/input.jsonl"
    RESULT_VARIABLE code
    OUTPUT_VARIABLE stdout_text
    ERROR_VARIABLE stderr_text
    TIMEOUT 15)

if(NOT code EQUAL 0)
    message(FATAL_ERROR "minos serve exited ${code}:\n${stdout_text}\n${stderr_text}")
endif()

string(REPLACE "\r\n" "\n" stdout_norm "${stdout_text}")
string(STRIP "${stdout_norm}" stdout_trimmed)
string(REPLACE "\n" ";" lines "${stdout_trimmed}")
list(LENGTH lines line_count)
if(NOT line_count EQUAL 4)
    message(FATAL_ERROR "Expected 4 response lines, got ${line_count}:\n${stdout_text}")
endif()

list(GET lines 0 l0)
list(GET lines 1 l1)
list(GET lines 2 l2)
list(GET lines 3 l3)

# Line 0: hello
string(JSON l0_op GET "${l0}" "op")
string(JSON l0_range0 GET "${l0}" "contract_range" 0)
string(JSON l0_fam GET "${l0}" "families")
if(NOT l0_op STREQUAL "hello" OR NOT l0_range0 STREQUAL "1.0" OR NOT l0_fam STREQUAL "1.0")
    message(FATAL_ERROR "Unexpected hello response: ${l0}")
endif()

# Line 1: describe
string(JSON l1_op GET "${l1}" "op")
string(JSON l1_opts LENGTH "${l1}" "options")
if(NOT l1_op STREQUAL "describe" OR l1_opts LESS 22)
    message(FATAL_ERROR "Unexpected describe response: ${l1}")
endif()

# Line 2: out-of-range contract 9.0 -> error without closing process
string(JSON l2_op GET "${l2}" "op")
string(JSON l2_code GET "${l2}" "code")
string(JSON l2_found GET "${l2}" "found")
if(NOT l2_op STREQUAL "error" OR NOT l2_code STREQUAL "contract_version_unsupported" OR
   NOT l2_found STREQUAL "9.0")
    message(FATAL_ERROR "Unexpected error response for 9.0: ${l2}")
endif()

# Line 3: validate still processed after 9.0 error
string(JSON l3_op GET "${l3}" "op")
string(JSON l3_tok GET "${l3}" "token")
string(JSON l3_ok GET "${l3}" "ok")
if(NOT l3_op STREQUAL "validate" OR NOT l3_tok EQUAL 17 OR NOT l3_ok)
    message(FATAL_ERROR "Unexpected validate response after 9.0 error: ${l3}")
endif()

file(REMOVE_RECURSE "${TEST_ROOT}")
