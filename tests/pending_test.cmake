# A file the port does not convert yet stops the run by its name: runs preburst_port --headless from the package into
# Pioneer 2 with SCRIPT's presses and asks by --start-floor for FLOOR, a floor one of whose files the package leaves
# out for a later step (importer/rules.cpp's later rows, recorded in the package by importer/import.cpp):
#   cmake -DNAME=<test> -DPREBURST_PORT=<preburst_port> -DPACKAGE=<preburst.pkg> -DSCRIPT=<episode<n>_input.txt>
#         -DTICKS=<n> -DFLOOR=<episode>:<floor> -DFILE=<a pattern of the file's name> -DSTEP=<n>
#         -DVERSION_HEADER=<preburst_version.h> -P pending_test.cmake
# The run must end before TICKS and not with 0, and its stderr must have the line of sonarlib's DVD kit
# (kits/dolphin_sdk/src/dvd.c) that names a file FILE matches and gives the row's reason, which begins with the step
# STEP that converts it. Without the record the open would fail quietly and the game would call a null task some
# frames later.
#
# The stop is an abort, so sonarlib's crash report follows the line, on stderr headless, and must name the abort, the
# port's version as the build wrote it into VERSION_HEADER (cmake/version.cmake), the importer's, and under "port:"
# the adapter's lines: a headless run and its ticks, the main loop's phase, and the floor line with FLOOR's episode,
# the ask's tick and no arrival (adapter/preburst_port.c, crash_lines). On Linux, where the report names the stack's
# functions from the program's symbol table, a frame must name the DVD function the line names.
#
# The run has no core dump where a shell can turn it off, since its end is the one expected. When PACKAGE names no
# file, as before `./preburst import` has written one, it prints the line the test's SKIP_REGULAR_EXPRESSION matches
# and returns.
cmake_minimum_required(VERSION 3.25)

foreach(variable IN ITEMS NAME PREBURST_PORT PACKAGE SCRIPT TICKS FLOOR FILE STEP VERSION_HEADER)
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
# A POSIX host's shell turns core files off, as a crash's core is no use here; Windows writes none.
if(NOT CMAKE_HOST_WIN32)
    find_program(shell sh)
endif()
if(shell)
    set(command "${shell}" -c "ulimit -c 0 && exec \"$@\"" sh ${command}) # no ';': it would end a list's item
endif()
execute_process(COMMAND ${command} RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE stderr TIMEOUT 900)

# stderr's last 6000 bytes, for a failure's message.
set(shown "${stderr}")
string(LENGTH "${shown}" length)
if(length GREATER 6000)
    math(EXPR from "${length} - 6000")
    string(SUBSTRING "${shown}" ${from} -1 shown)
endif()

string(CONCAT wanted "(DVD[A-Za-z]+)\\(\\): '[^'\n]*${FILE}' is not in the package: the port does not convert it yet "
                     "\\(step ${STEP}: [^\n]*\\)\\. The game cannot go on without a file the disc has\\.")
string(REGEX MATCH "${wanted}" line "${stderr}")
set(opener "${CMAKE_MATCH_1}")
message("${NAME}: exit ${result}: ${line}")
if(result EQUAL 0 OR output MATCHES "preburst: ticks " OR line STREQUAL "")
    message(FATAL_ERROR "${NAME}: the run to ${FLOOR} did not stop at a file ${FILE} the port does not convert yet, "
                        "naming it and step ${STEP}:\n${output}${shown}")
endif()

# The crash report.
file(READ "${VERSION_HEADER}" header)
if(NOT header MATCHES "#define PREBURST_VERSION \"([^\"\n]+)\"")
    message(FATAL_ERROR "${NAME}: ${VERSION_HEADER} defines no PREBURST_VERSION:\n${header}")
endif()
string(REPLACE "+" "\\+" version "${CMAKE_MATCH_1}")
string(REGEX MATCH "^[0-9]+" episode "${FLOOR}")
string(CONCAT port_lines "\nport:\nrun: headless, ticks [0-9]+\nphase: [0-9]+\n"
                         "floor: ${episode}:[0-9]+ area [0-9]+ asked [0-9]+ arrived -1 tick [0-9]+\n")
set(parts "sonarlib crash report\n" "\ncause: SIGABRT[^\n]*\n" "\nport version: ${version}\n"
          "\npackage version: preburst [0-9]+\n" "${port_lines}")
if(CMAKE_HOST_SYSTEM_NAME STREQUAL "Linux")
    list(APPEND parts "\\(${opener}\\+0x[0-9a-f]+\\) \\[0x[0-9a-f]+\\]\n")
endif()
foreach(part IN LISTS parts)
    string(REGEX MATCH "${part}" found "${stderr}")
    string(STRIP "${found}" found)
    message("${NAME}: report: ${found}")
    if(found STREQUAL "")
        message(FATAL_ERROR "${NAME}: the stop's crash report has no match for \"${part}\":\n${shown}")
    endif()
endforeach()
