# Runs preburst_port --headless from the package once, answering YES to the time set's first message:
#   cmake -DPREBURST_PORT=<preburst_port> -DPACKAGE=<preburst.pkg> -DSCRIPT=<calendar_input.txt> -DTICKS=<n>
#         -P calendar_test.cmake
# YES returns to the console's calendar: the game's main ends with OSResetSystem forcing the console's menu
# (shutdown_and_reset_system, init/SystemBootInit.cpp), which a host does not have, so the SDK kit ends the program. The
# run must exit 0 before the limit's tick, with no run line, the kit's line for the menu once and no reset, which would
# launch the game again into the same message, as it did before the kit ended the program.
#
# When PACKAGE names no file, as before `./preburst import` has written one, it prints the line the test's
# SKIP_REGULAR_EXPRESSION matches and returns.
cmake_minimum_required(VERSION 3.25)

foreach(variable IN ITEMS PREBURST_PORT PACKAGE SCRIPT TICKS)
    if("${${variable}}" STREQUAL "")
        message(FATAL_ERROR "preburst_calendar: ${variable} is not set")
    endif()
endforeach()
if(NOT EXISTS "${PACKAGE}")
    message("preburst_calendar: skipped, no package at ${PACKAGE}: ./preburst import writes it")
    return()
endif()

execute_process(COMMAND "${PREBURST_PORT}" --package "${PACKAGE}" --headless --ticks "${TICKS}"
                        --input-script "${SCRIPT}"
                RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE errors TIMEOUT 900)
string(REGEX MATCHALL "forces the console's menu" menus "${errors}")
string(REGEX MATCHALL "os: reset with code" resets "${errors}")
list(LENGTH menus menu_count)
list(LENGTH resets reset_count)
message("preburst_calendar: exit ${result}, the menu ${menu_count} times, resets ${reset_count}")
set(shown "${errors}")
string(LENGTH "${shown}" length)
if(length GREATER 4000)
    math(EXPR from "${length} - 4000")
    string(SUBSTRING "${shown}" ${from} -1 shown)
endif()
if(NOT result EQUAL 0 OR NOT menu_count EQUAL 1 OR NOT reset_count EQUAL 0)
    message(FATAL_ERROR "preburst_calendar: YES did not end the program once, cleanly and without a reset:\n${shown}")
endif()
if(output MATCHES "preburst: ticks ")
    message(FATAL_ERROR "preburst_calendar: the run reached the limit's tick, so YES did not end it:\n${output}")
endif()
