cmake_minimum_required(VERSION 3.25)

if(NOT DEFINED RUNTIME_EXE OR NOT EXISTS "${RUNTIME_EXE}")
    message(FATAL_ERROR "RUNTIME_EXE must name the built Runtime")
endif()

execute_process(
    COMMAND "${RUNTIME_EXE}" --qa-capabilities
            --core "must-not-be-opened.dll" --rom "must-not-be-opened.rom"
    RESULT_VARIABLE result
    OUTPUT_VARIABLE output
    ERROR_VARIABLE errors
    TIMEOUT 10)

if(NOT result EQUAL 0)
    message(FATAL_ERROR
        "capability query failed with ${result}\nstdout:\n${output}\nstderr:\n${errors}")
endif()

set(marker "AYTHER_QA_CAPABILITIES ")
string(FIND "${output}" "${marker}" marker_at)
if(marker_at EQUAL -1)
    message(FATAL_ERROR "capability query omitted its marker:\n${output}")
endif()
string(LENGTH "${marker}" marker_length)
math(EXPR json_at "${marker_at} + ${marker_length}")
string(SUBSTRING "${output}" ${json_at} -1 json_tail)
string(FIND "${json_tail}" "\n" line_end)
if(line_end EQUAL -1)
    set(json "${json_tail}")
else()
    string(SUBSTRING "${json_tail}" 0 ${line_end} json)
endif()
string(FIND "${json_tail}" "${marker}" duplicate_at)
if(NOT duplicate_at EQUAL -1)
    message(FATAL_ERROR "capability query emitted more than one report")
endif()

foreach(field IN ITEMS schema runtime_version engine_version contracts capabilities)
    string(JSON field_type ERROR_VARIABLE json_error TYPE "${json}" "${field}")
    if(NOT json_error STREQUAL "NOTFOUND")
        message(FATAL_ERROR "invalid or missing JSON field '${field}': ${json_error}")
    endif()
endforeach()

string(JSON schema GET "${json}" schema)
string(JSON capability_count LENGTH "${json}" capabilities)
if(NOT schema STREQUAL "1.0")
    message(FATAL_ERROR "unexpected capability schema: ${json}")
endif()
if(EXPECT_FULL)
    foreach(contract IN ITEMS engine hd_state)
        string(JSON contract_version GET "${json}" contracts ${contract} 0)
        if(NOT contract_version STREQUAL "1.0")
            message(FATAL_ERROR "unexpected ${contract} contract: ${json}")
        endif()
    endforeach()
    foreach(contract IN ITEMS runtime evidence)
        string(JSON contract_version GET "${json}" contracts ${contract} 0)
        if(NOT contract_version STREQUAL "2.0")
            message(FATAL_ERROR "unexpected ${contract} contract: ${json}")
        endif()
    endforeach()
    # Spec 012 (RF-1.4, RNF-4): Runtime offers protocol 2.0 only.
    string(JSON runtime_count LENGTH "${json}" contracts runtime)
    if(NOT runtime_count EQUAL 1)
        message(FATAL_ERROR "Runtime must offer only protocol 2.0: ${json}")
    endif()
    # Engine spec 007: `take_format_v10` is appended when the linked Engine loads takes
    # of format 10; a Runtime built with an older Engine offers the other 14.
    if(capability_count EQUAL 15)
        string(JSON take_format_capability GET "${json}" capabilities 14)
        if(NOT take_format_capability STREQUAL "take_format_v10")
            message(FATAL_ERROR "unexpected 15th capability: ${json}")
        endif()
    elseif(NOT capability_count EQUAL 14)
        message(FATAL_ERROR "Runtime omitted required capabilities: ${json}")
    endif()
    string(JSON visible_capability GET "${json}" capabilities 10)
    string(JSON inspection_capability GET "${json}" capabilities 11)
    # Spec 006 (RF-4.4): pad timelines are a capability of their own.
    string(JSON timeline_capability GET "${json}" capabilities 12)
    # Spec 006 (RF-7.3): the window can close itself after the natural end.
    string(JSON close_capability GET "${json}" capabilities 13)
    if(NOT visible_capability STREQUAL "visible_replay_v1" OR
       NOT inspection_capability STREQUAL "inspection_v1" OR
       NOT timeline_capability STREQUAL "timeline_replay_v1" OR
       NOT close_capability STREQUAL "close_at_end_v1")
        message(FATAL_ERROR
            "Runtime omitted visible replay, inspection, timelines or close at end: ${json}")
    endif()
    foreach(limit IN ITEMS fact_bytes batch_bytes live_occurrences
                           audio_channels sample_rate cancel_milliseconds)
        string(JSON limit_value GET "${json}" limits ${limit})
        if(limit_value LESS_EQUAL 0)
            message(FATAL_ERROR "invalid ${limit} capability limit: ${json}")
        endif()
    endforeach()
else()
    string(JSON observation GET "${json}" contracts engine_observation)
    if(NOT observation STREQUAL "1.0" OR NOT capability_count EQUAL 0)
        message(FATAL_ERROR "ordinary Runtime overclaimed QA support: ${json}")
    endif()
endif()

foreach(forbidden IN ITEMS
        "AYTHER_RESERVATION"
        "SDL_Init"
        "must-not-be-opened.dll"
        "must-not-be-opened.rom")
    string(FIND "${output}${errors}" "${forbidden}" forbidden_at)
    if(NOT forbidden_at EQUAL -1)
        message(FATAL_ERROR
            "capability query touched or claimed forbidden state '${forbidden}'")
    endif()
endforeach()

message(STATUS "Runtime QA capability query: ${json}")
