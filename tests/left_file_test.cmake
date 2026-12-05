# A file the importer leaves out on purpose is named with its reason and the game goes on: runs preburst_port
# --headless from the package into Pioneer 2 with SCRIPT's presses and asks by --start-floor for FLOOR, past a file of
# the disc the package leaves out (importer/rules.cpp's leave rows, recorded in the package by importer/import.cpp):
#   cmake -DNAME=<test> -DPREBURST_PORT=<preburst_port> -DPACKAGE=<preburst.pkg> -DSCRIPT=<episode<n>_input.txt>
#         -DTICKS=<n> -DFLOOR=<episode>:<floor> -DFILE=<a pattern of the file's name> -DREASON=<its reason's start>
#         -P left_file_test.cmake
# The run must end at TICKS with exit 0 and its line, its floor line must show the arrival on FLOOR, and its stderr
# must have the line of sonarlib's DVD kit (kits/dolphin_sdk/src/dvd.c) that names a file FILE matches and gives the
# row's reason, which begins with REASON. Without the record the open would warn of a name the disc never had. A file
# left for a later step would stop the game instead; the importer leaves none now. When PACKAGE names no file, as
# before `./preburst import` has written one, it prints the line the test's SKIP_REGULAR_EXPRESSION matches and returns.
cmake_minimum_required(VERSION 3.25)

foreach(variable IN ITEMS NAME PREBURST_PORT PACKAGE SCRIPT TICKS FLOOR FILE REASON)
    if("${${variable}}" STREQUAL "")
        message(FATAL_ERROR "preburst_left_file: ${variable} is not set")
    endif()
endforeach()
if(NOT EXISTS "${PACKAGE}")
    message("${NAME}: skipped, no package at ${PACKAGE}: ./preburst import writes it")
    return()
endif()

execute_process(COMMAND "${PREBURST_PORT}" --package "${PACKAGE}" --headless --ticks "${TICKS}" --input-script
                        "${SCRIPT}" --start-floor "${FLOOR}"
                RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE stderr TIMEOUT 900)

# stderr's last 6000 bytes, for a failure's message.
set(shown "${stderr}")
string(LENGTH "${shown}" length)
if(length GREATER 6000)
    math(EXPR from "${length} - 6000")
    string(SUBSTRING "${shown}" ${from} -1 shown)
endif()

string(CONCAT wanted "DVD[A-Za-z]+\\(\\): '[^'\n]*${FILE}' is not in the package: the port has no use for it "
                     "\\(${REASON}[^\n]*\\)\n")
string(REGEX MATCH "${wanted}" line "${stderr}")
string(STRIP "${line}" line)
string(REGEX MATCH "preburst: ticks ${TICKS} [^\n]*" run "${output}")
string(REGEX MATCH "preburst_floor: ${FLOOR} area [0-9]+ asked [0-9]+ arrived [0-9]+ tick [0-9]+" floor "${output}")
message("${NAME}: exit ${result}\n${line}\n${run}\n${floor}")
if(NOT result EQUAL 0 OR line STREQUAL "" OR run STREQUAL "" OR floor STREQUAL "")
    message(FATAL_ERROR "${NAME}: the run to ${FLOOR} did not go on past a file ${FILE} the port leaves out, naming "
                        "it and its reason, to its last tick on the floor:\n${output}${shown}")
endif()
