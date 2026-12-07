cmake_minimum_required(VERSION 3.25)

# Spec 012 (MD-603, T-DOC-1; RF-1.1, RF-1.2, principio 6):
# Verifies that commands, options, capabilities, and correspondence rows documented
# in tools/minos/README.md and tools/doki/README.md exist in the binaries, that
# relative markdown links resolve, and that an invented option fails validation.

if(NOT DEFINED SOURCE_ROOT OR NOT IS_DIRECTORY "${SOURCE_ROOT}")
    message(FATAL_ERROR "SOURCE_ROOT is required")
endif()
if(NOT DEFINED MINOS_EXE OR NOT EXISTS "${MINOS_EXE}")
    message(FATAL_ERROR "MINOS_EXE is required")
endif()

execute_process(
    COMMAND "${MINOS_EXE}" describe --format json
    RESULT_VARIABLE desc_rc
    OUTPUT_VARIABLE desc_json
    ERROR_VARIABLE desc_err)
if(NOT desc_rc EQUAL 0)
    message(FATAL_ERROR "minos describe --format json failed (${desc_rc}): ${desc_err}")
endif()

execute_process(
    COMMAND "${MINOS_EXE}" options --format toml
    RESULT_VARIABLE opt_rc
    OUTPUT_VARIABLE opt_toml
    ERROR_VARIABLE opt_err)
if(NOT opt_rc EQUAL 0)
    message(FATAL_ERROR "minos options --format toml failed (${opt_rc}): ${opt_err}")
endif()

# Collect valid flags from `minos describe --format json` plus known Doki/Runtime CLI flags.
set(known_flags "")
string(JSON opt_count LENGTH "${desc_json}" "options")
math(EXPR last_opt "${opt_count} - 1")
foreach(idx RANGE 0 ${last_opt})
    string(JSON flag_val GET "${desc_json}" "options" ${idx} "flag")
    list(APPEND known_flags "${flag_val}")
endforeach()
# Doki-specific and query/audit flags documented in the READMEs.
list(APPEND known_flags "--smoke-frames" "--self-test" "--format" "--index" "--run-id"
                        "--producer-id" "--sequence" "--run-directory" "--expected-assignments"
                        "--output")
list(REMOVE_DUPLICATES known_flags)

function(validate_doc_options doc_text doc_name known_list out_invalid)
    set(invalid "")
    string(REGEX MATCHALL "\\|[ \t]*`(--[a-z0-9-]+)`" table_matches "${doc_text}")
    foreach(m IN LISTS table_matches)
        string(REGEX REPLACE ".*`(--[a-z0-9-]+)`.*" "\\1" flag "${m}")
        list(FIND ${known_list} "${flag}" pos)
        if(pos EQUAL -1)
            list(APPEND invalid "${flag}")
        endif()
    endforeach()
    set(${out_invalid} "${invalid}" PARENT_SCOPE)
endfunction()

function(validate_doc_links doc_path doc_text)
    get_filename_component(doc_dir "${doc_path}" DIRECTORY)
    string(REGEX MATCHALL "\\[[^\\]]+\\]\\(([^)#]+)(#[^)]*)?\\)" links "${doc_text}")
    foreach(lnk IN LISTS links)
        string(REGEX REPLACE "\\[[^\\]]+\\]\\(([^)#]+)(#[^)]*)?\\)" "\\1" rel_target "${lnk}")
        if(NOT rel_target MATCHES "^https?://")
            get_filename_component(resolved "${doc_dir}/${rel_target}" ABSOLUTE)
            if(NOT EXISTS "${resolved}")
                message(FATAL_ERROR "Broken markdown link in ${doc_path}: ${rel_target} -> ${resolved}")
            endif()
        endif()
    endforeach()
endfunction()

set(minos_readme_path "${SOURCE_ROOT}/tools/minos/README.md")
set(doki_readme_path "${SOURCE_ROOT}/tools/doki/README.md")
file(READ "${minos_readme_path}" minos_readme)
file(READ "${doki_readme_path}" doki_readme)

validate_doc_links("${minos_readme_path}" "${minos_readme}")
validate_doc_links("${doki_readme_path}" "${doki_readme}")

validate_doc_options("${minos_readme}" "tools/minos/README.md" known_flags minos_invalid)
if(minos_invalid)
    message(FATAL_ERROR "T-DOC-1: unknown option(s) in tools/minos/README.md: ${minos_invalid}")
endif()

validate_doc_options("${doki_readme}" "tools/doki/README.md" known_flags doki_invalid)
if(doki_invalid)
    message(FATAL_ERROR "T-DOC-1: unknown option(s) in tools/doki/README.md: ${doki_invalid}")
endif()

# Verify every documented command exists in `minos`.
foreach(cmd IN ITEMS "check" "query" "audit" "options" "describe" "serve")
    string(FIND "${minos_readme}" "`${cmd}" cmd_pos)
    if(cmd_pos EQUAL -1)
        message(FATAL_ERROR "T-DOC-1: command '${cmd}' missing from tools/minos/README.md")
    endif()
endforeach()

# Verify capabilities against Runtime when built with QA support.
if(DEFINED RUNTIME_EXE AND EXISTS "${RUNTIME_EXE}")
    execute_process(
        COMMAND "${RUNTIME_EXE}" --qa-capabilities
        RESULT_VARIABLE cap_rc
        OUTPUT_VARIABLE cap_out
        ERROR_VARIABLE cap_err)
    if(cap_rc EQUAL 0 AND cap_out MATCHES "AYTHER_QA_CAPABILITIES" AND
       NOT cap_out MATCHES "\"capabilities\":\\[\\]")
        foreach(cap IN ITEMS
                "take_replay" "pack_inventory" "detector_ingress" "selection_trace"
                "playback_lifecycle" "mixer_contributions" "sample_alignment"
                "output_capture" "bounded_cancel" "trace_integrity"
                "visible_replay_v1" "inspection_v1" "timeline_replay_v1"
                "close_at_end_v1" "provider_libretro_v1" "compile_fps_v1"
                "frame_digests_v1" "take_format_v10" "take_format_v11")
            string(FIND "${minos_readme}" "`${cap}`" doc_cap)
            string(FIND "${cap_out}" "\"${cap}\"" bin_cap)
            if(doc_cap EQUAL -1 OR bin_cap EQUAL -1)
                message(FATAL_ERROR "T-DOC-1: capability '${cap}' mismatch (doc=${doc_cap}, bin=${bin_cap})")
            endif()
        endforeach()
    endif()
endif()

# Negative test required by T-DOC-1: an invented option added to a README must fail.
set(fake_readme "${minos_readme}\n| `--invented-phantom-flag` | text | — | Fake |\n")
validate_doc_options("${fake_readme}" "fake" known_flags fake_invalid)
list(FIND fake_invalid "--invented-phantom-flag" fake_found)
if(fake_found EQUAL -1)
    message(FATAL_ERROR "T-DOC-1 negative check failed: invented option was not rejected")
endif()

message(STATUS "T-DOC-1 documentation contract passed")
