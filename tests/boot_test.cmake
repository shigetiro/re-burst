# Runs osp_port --headless from the package twice, to the title (sonarlib's docs/steps/pso-14.md, Tests):
#   cmake -DOSP_PORT=<osp_port> -DPACKAGE=<osp.pkg> -DTICKS=<n> -P boot_test.cmake
# Each run is the game's boot on the null sinks, deterministic, ended at the limit's tick. Each must exit 0 with one
# line, the line must show the game's main loop entering phases 1, 10 and 2 in that order (the logos, the boot's load
# and the title; others may come between them), and the game's sound must have mixed loud frames. The two lines must
# be the same, the last frame's hash included, as the boot is deterministic. It needs no input.
#
# It prints both lines. When PACKAGE names no file, as before `./osp import` has written one, it prints the line the
# test's SKIP_REGULAR_EXPRESSION matches and returns.
cmake_minimum_required(VERSION 3.25)

foreach(variable IN ITEMS OSP_PORT PACKAGE TICKS)
    if("${${variable}}" STREQUAL "")
        message(FATAL_ERROR "osp_boot: ${variable} is not set")
    endif()
endforeach()
if(NOT EXISTS "${PACKAGE}")
    message("osp_boot: skipped, no package at ${PACKAGE}: ./osp import writes it")
    return()
endif()

set(pattern "osp: ticks ([0-9]+) frames ([0-9]+) audio ([0-9]+) loud ([0-9]+) phases ([-+0-9 ]+) hash ([0-9a-f]+)")
set(lines "")
foreach(run IN ITEMS 1 2)
    string(TIMESTAMP started "%s")
    execute_process(COMMAND "${OSP_PORT}" --package "${PACKAGE}" --headless --ticks "${TICKS}"
                    RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE errors TIMEOUT 900)
    string(TIMESTAMP ended "%s")
    math(EXPR seconds "${ended} - ${started}")
    string(REGEX MATCHALL "osp: [^\n]*" found "${output}")
    list(LENGTH found count)
    message("run ${run}: exit ${result}, ${seconds} s: ${found}")
    string(LENGTH "${errors}" length)
    if(length GREATER 4000)
        math(EXPR from "${length} - 4000")
        string(SUBSTRING "${errors}" ${from} -1 errors)
    endif()
    if(NOT result EQUAL 0 OR NOT count EQUAL 1 OR NOT found MATCHES "^${pattern}$")
        message(FATAL_ERROR "osp_boot: run ${run} did not exit 0 with one line:\n${output}${errors}")
    endif()
    list(APPEND lines "${found}")
endforeach()

# The phases, in order: 1, 10 and 2 each after the last.
string(REGEX MATCH "${pattern}" line "${found}")
set(loud "${CMAKE_MATCH_4}")
string(REPLACE " " ";" phases "${CMAKE_MATCH_5}")
set(wanted 1 10 2)
foreach(phase IN LISTS phases)
    list(LENGTH wanted left)
    if(left GREATER 0)
        list(GET wanted 0 next)
        if(phase STREQUAL next)
            list(REMOVE_AT wanted 0)
        endif()
    endif()
endforeach()
if(NOT wanted STREQUAL "")
    message(FATAL_ERROR "osp_boot: the game did not enter phases 1, 10 and 2 in order; it waited for ${wanted}:\n"
                        "${line}")
endif()
if(NOT loud GREATER 0)
    message(FATAL_ERROR "osp_boot: the game's sound mixed no loud frame:\n${line}")
endif()

list(GET lines 0 first)
list(GET lines 1 second)
if(NOT first STREQUAL second)
    message(FATAL_ERROR "osp_boot: the two runs' lines differ, so the boot is not deterministic:\n${first}\n${second}")
endif()
