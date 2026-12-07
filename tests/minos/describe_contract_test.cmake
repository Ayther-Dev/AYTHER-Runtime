cmake_minimum_required(VERSION 3.25)

# MD-202 (RF-2.1, RNF-4): `minos describe --format json` emits contract "1.0" and one
# OptionDescription per entry of the descriptor table conforming to plan §2.10.
if(NOT DEFINED CHECK_EXE)
    message(FATAL_ERROR "CHECK_EXE is required")
endif()

execute_process(
    COMMAND "${CHECK_EXE}" describe --format json
    RESULT_VARIABLE code
    OUTPUT_VARIABLE json_out
    ERROR_VARIABLE err_out
    TIMEOUT 15)
if(NOT code EQUAL 0)
    message(FATAL_ERROR "minos describe failed (${code}):\n${json_out}\n${err_out}")
endif()

string(JSON contract GET "${json_out}" "contract")
if(NOT contract STREQUAL "1.0")
    message(FATAL_ERROR "Expected contract=1.0, got '${contract}'")
endif()

string(JSON options_type TYPE "${json_out}" "options")
if(NOT options_type STREQUAL "ARRAY")
    message(FATAL_ERROR "Expected options ARRAY, got '${options_type}'")
endif()

string(JSON option_count LENGTH "${json_out}" "options")
if(option_count LESS 22)
    message(FATAL_ERROR "Expected at least 22 options, got ${option_count}")
endif()

math(EXPR last_idx "${option_count} - 1")
foreach(idx RANGE 0 ${last_idx})
    foreach(req_field IN ITEMS id flag kind repeatable required depends_on category side description_en)
        string(JSON ftype ERROR_VARIABLE jerr TYPE "${json_out}" "options" ${idx} "${req_field}")
        if(jerr)
            message(FATAL_ERROR "Option ${idx} missing '${req_field}': ${jerr}")
        endif()
    endforeach()

    string(JSON id_val GET "${json_out}" "options" ${idx} "id")
    string(JSON flag_val GET "${json_out}" "options" ${idx} "flag")
    string(JSON kind_val GET "${json_out}" "options" ${idx} "kind")
    string(JSON side_val GET "${json_out}" "options" ${idx} "side")
    string(JSON desc_val GET "${json_out}" "options" ${idx} "description_en")
    string(JSON deps_type TYPE "${json_out}" "options" ${idx} "depends_on")
    string(JSON rep_type TYPE "${json_out}" "options" ${idx} "repeatable")
    string(JSON req_type TYPE "${json_out}" "options" ${idx} "required")

    if(id_val STREQUAL "" OR NOT flag_val MATCHES "^--" OR desc_val STREQUAL "")
        message(FATAL_ERROR "Option ${idx} has invalid id/flag/description_en")
    endif()
    if(NOT kind_val MATCHES "^(text|path|choice|unsigned_integer|key_value|boolean)$")
        message(FATAL_ERROR "Option ${idx} invalid kind '${kind_val}'")
    endif()
    if(NOT side_val MATCHES "^(shared|a|b)$")
        message(FATAL_ERROR "Option ${idx} invalid side '${side_val}'")
    endif()
    if(NOT deps_type STREQUAL "ARRAY" OR NOT rep_type STREQUAL "BOOLEAN" OR NOT req_type STREQUAL "BOOLEAN")
        message(FATAL_ERROR "Option ${idx} invalid field types")
    endif()
    if(kind_val STREQUAL "choice")
        string(JSON values_type ERROR_VARIABLE verr TYPE "${json_out}" "options" ${idx} "values")
        if(verr OR NOT values_type STREQUAL "ARRAY")
            message(FATAL_ERROR "Choice option ${idx} (${id_val}) missing values array")
        endif()
    endif()
endforeach()

execute_process(
    COMMAND "${CHECK_EXE}" describe --format xml
    RESULT_VARIABLE bad_code
    OUTPUT_VARIABLE bad_out
    ERROR_VARIABLE bad_err
    TIMEOUT 15)
if(NOT bad_code EQUAL 3 OR NOT bad_err MATCHES "minos_error: invalid_describe_invocation")
    message(FATAL_ERROR "Invalid describe format must exit 3 with invalid_describe_invocation")
endif()
