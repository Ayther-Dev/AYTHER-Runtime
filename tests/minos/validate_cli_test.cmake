cmake_minimum_required(VERSION 3.25)

# MD-204 (RF-2.3): `minos validate --level form|materials --request <file> --format json`
# returns ValidationResult with fields, codes, diagnostics, and ok.
if(NOT DEFINED CHECK_EXE OR NOT DEFINED TEST_ROOT)
    message(FATAL_ERROR "CHECK_EXE and TEST_ROOT are required")
endif()

file(REMOVE_RECURSE "${TEST_ROOT}")
file(MAKE_DIRECTORY "${TEST_ROOT}")

# 1. Valid form request
file(WRITE "${TEST_ROOT}/valid.json"
    "{\"token\":1,\"request\":{\"runtime\":[\"r.exe\"],\"rom\":[\"g.md\"],\"take\":[\"t.arp\"],\"output\":[\"${TEST_ROOT}/out\"]}}")
execute_process(
    COMMAND "${CHECK_EXE}" validate --level form --request "${TEST_ROOT}/valid.json" --format json
    RESULT_VARIABLE c1
    OUTPUT_VARIABLE o1
    ERROR_VARIABLE e1)
if(NOT c1 EQUAL 0)
    message(FATAL_ERROR "valid form failed (${c1}): ${o1} ${e1}")
endif()
string(JSON ok1 GET "${o1}" "ok")
string(JSON fields1_len LENGTH "${o1}" "fields")
if(NOT ok1 OR NOT fields1_len EQUAL 0)
    message(FATAL_ERROR "Expected ok=true and empty fields: ${o1}")
endif()

# 2. Invalid form request (missing rom + unknown option)
file(WRITE "${TEST_ROOT}/invalid_form.json"
    "{\"token\":2,\"request\":{\"runtime\":[\"r.exe\"],\"take\":[\"t.arp\"],\"output\":[\"${TEST_ROOT}/out\"]}}")
execute_process(
    COMMAND "${CHECK_EXE}" validate --level form --request "${TEST_ROOT}/invalid_form.json" --format json
    RESULT_VARIABLE c2
    OUTPUT_VARIABLE o2
    ERROR_VARIABLE e2)
if(NOT c2 EQUAL 0)
    message(FATAL_ERROR "invalid_form failed (${c2}): ${o2} ${e2}")
endif()
string(JSON ok2 GET "${o2}" "ok")
string(JSON f2_id GET "${o2}" "fields" 0 "id")
string(JSON f2_code GET "${o2}" "fields" 0 "codes" 0)
string(JSON f2_diag_type TYPE "${o2}" "fields" 0 "diagnostics")
if(ok2 OR NOT f2_id STREQUAL "rom" OR
   NOT f2_code STREQUAL "missing_required_option" OR NOT f2_diag_type STREQUAL "ARRAY")
    message(FATAL_ERROR "Unexpected invalid_form output: ${o2}")
endif()

# 3. Missing material on disk (--level materials)
file(WRITE "${TEST_ROOT}/missing_mat.json"
    "{\"token\":3,\"request\":{\"runtime\":[\"${TEST_ROOT}/no_rt.exe\"],\"rom\":[\"${TEST_ROOT}/no.md\"],\"core\":[\"${TEST_ROOT}/no.dll\"],\"take\":[\"${TEST_ROOT}/no.arp\"],\"output\":[\"${TEST_ROOT}/out\"]}}")
execute_process(
    COMMAND "${CHECK_EXE}" validate --level materials --request "${TEST_ROOT}/missing_mat.json" --format json
    RESULT_VARIABLE c3
    OUTPUT_VARIABLE o3
    ERROR_VARIABLE e3)
if(NOT c3 EQUAL 0)
    message(FATAL_ERROR "missing_mat failed (${c3}): ${o3} ${e3}")
endif()
string(JSON ok3 GET "${o3}" "ok")
string(JSON f3_id GET "${o3}" "fields" 0 "id")
string(JSON f3_code GET "${o3}" "fields" 0 "codes" 0)
if(ok3 OR NOT f3_id STREQUAL "runtime" OR
   NOT f3_code STREQUAL "material_not_found")
    message(FATAL_ERROR "Unexpected missing_mat output: ${o3}")
endif()

file(REMOVE_RECURSE "${TEST_ROOT}")
