# Runs preburst_port --headless from the package once past the title, recorded, with two players seated by press:
#   cmake -DPREBURST_PORT=<preburst_port> -DPACKAGE=<preburst.pkg> -DSCRIPT=<seats_input.txt> -DTICKS=<n>
#         -DSL_REPLAY=<sl-replay> -DOUT_DIR=<dir> -P seats_test.cmake
# SCRIPT says `seats press` and adds two gamepads at retrace 0: neither has a port until it presses Start, the second
# first. The recording, as sl-replay shows it, must connect port 0 at the second's press, retrace 20, and port 1 at
# the first's, retrace 40, and no other port before them. The line (run_port.cmake) must show the game's main loop
# entering phases 1, 10, 3 and 1, as preburst_boot's does: the game boots with no controller until the first press,
# and player 1's presses take it past the agreement and the time set to the title.
#
# When PACKAGE names no file, as before `./preburst import` has written one, it prints the line the test's
# SKIP_REGULAR_EXPRESSION matches and returns.
cmake_minimum_required(VERSION 3.25)

foreach(variable IN ITEMS PREBURST_PORT PACKAGE SCRIPT TICKS SL_REPLAY OUT_DIR)
    if("${${variable}}" STREQUAL "")
        message(FATAL_ERROR "preburst_seats: ${variable} is not set")
    endif()
endforeach()
if(NOT EXISTS "${PACKAGE}")
    message("preburst_seats: skipped, no package at ${PACKAGE}: ./preburst import writes it")
    return()
endif()

include("${CMAKE_CURRENT_LIST_DIR}/run_port.cmake")
file(REMOVE_RECURSE "${OUT_DIR}")
file(MAKE_DIRECTORY "${OUT_DIR}")
set(recording "${OUT_DIR}/seats.slir")
set(PREBURST_RUN_ARGS --record "${recording}")
preburst_run_headless(preburst_seats "run" "${TICKS}" found card errors)
preburst_check_line(preburst_seats "${found}" 1 10 3 1)

execute_process(COMMAND "${SL_REPLAY}" show "${recording}" RESULT_VARIABLE result OUTPUT_VARIABLE shown
                ERROR_VARIABLE stderr)
if(NOT result EQUAL 0)
    message(FATAL_ERROR "preburst_seats: sl-replay show ${recording} exited ${result}:\n${stderr}")
endif()
# Each port's connections, in the order they landed: "<retrace> <port>".
string(REGEX MATCHALL "retrace [-0-9]+ port [0-9]+ connected" connections "${shown}")
set(seen "")
foreach(connection IN LISTS connections)
    string(REGEX REPLACE "retrace ([-0-9]+) port ([0-9]+) connected" "\\1 \\2" connection "${connection}")
    list(APPEND seen "${connection}")
endforeach()
if(NOT seen STREQUAL "20 0;40 1")
    string(REGEX MATCHALL "[^\n]* port [0-9]+ (connected|disconnected)[^\n]*" lines "${shown}")
    string(REPLACE ";" "\n" lines "${lines}")
    message(FATAL_ERROR "preburst_seats: the ports did not connect at the presses, port 0 at retrace 20 and port 1 "
                        "at retrace 40, but at \"${seen}\" (retrace port):\n${lines}")
endif()
message("preburst_seats: port 0 connected at retrace 20, port 1 at retrace 40")
