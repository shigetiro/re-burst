# A file the port does not convert yet stops the run by its name: runs preburst_port --headless from the package into
# Pioneer 2 with SCRIPT's presses and asks by --start-floor for FLOOR, a floor whose scene the package leaves out for a
# later step (importer/rules.cpp's later rows, recorded in the package by importer/import.cpp):
#   cmake -DNAME=<test> -DPREBURST_PORT=<preburst_port> -DPACKAGE=<preburst.pkg> -DSCRIPT=<episode<n>_input.txt>
#         -DTICKS=<n> -DFLOOR=<episode>:<floor> -DFILE=<a pattern of the file's name> -DSTEP=<n>
#         -P pending_test.cmake
# The run must end before TICKS and not with 0, and its stderr must have the line of sonarlib's DVD kit
# (kits/dolphin_sdk/src/dvd.c) that names a file FILE matches and gives the row's reason, which begins with the step
# STEP that converts it. Without the record the open would fail quietly and the game would call a null task some
# frames later. The run has no core dump where a shell can turn it off, since its end is the one expected. When
# PACKAGE names no file, as before `./preburst import` has written one, it prints the line the test's
# SKIP_REGULAR_EXPRESSION matches and returns.
cmake_minimum_required(VERSION 3.25)

foreach(variable IN ITEMS NAME PREBURST_PORT PACKAGE SCRIPT TICKS FLOOR FILE STEP)
    if("${${variable}}" STREQUAL "")
        message(FATAL_ERROR "preburst_pending: ${variable} is not set")
    endif()
endforeach()
if(NOT EXISTS "${PACKAGE}")
    message("${NAME}: skipped, no package at ${PACKAGE}: ./preburst import writes it")
    return()
endif()

set(command "${PREBURST_PORT}" --package "${PACKAGE}" --headless --ticks "${TICKS}" --input-script "${SCRIPT}"
            --start-floor "${FLOOR}")
find_program(shell sh)
if(shell)
    set(command "${shell}" -c "ulimit -c 0 && exec \"$@\"" sh ${command}) # no ';': it would end a list's item
endif()
execute_process(COMMAND ${command} RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE stderr TIMEOUT 900)

string(CONCAT wanted "DVD[A-Za-z]+\\(\\): '[^'\n]*${FILE}' is not in the package: the port does not convert it yet "
                     "\\(step ${STEP}: [^\n]*\\)\\. The game cannot go on without a file the disc has\\.")
string(REGEX MATCH "${wanted}" line "${stderr}")
message("${NAME}: exit ${result}: ${line}")
if(result EQUAL 0 OR output MATCHES "preburst: ticks " OR line STREQUAL "")
    set(shown "${stderr}")
    string(LENGTH "${shown}" length)
    if(length GREATER 4000)
        math(EXPR from "${length} - 4000")
        string(SUBSTRING "${shown}" ${from} -1 shown)
    endif()
    message(FATAL_ERROR "${NAME}: the run to ${FLOOR} did not stop at a file ${FILE} the port does not convert yet, "
                        "naming it and step ${STEP}:\n${output}${shown}")
endif()
