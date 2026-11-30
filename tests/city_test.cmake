# Runs preburst_port --headless from the package into Pioneer 2, offline, and walks there:
#   cmake -DPREBURST_PORT=<preburst_port> -DPACKAGE=<preburst.pkg> -DSCRIPT=<city_input.txt> -DTICKS=<n> -DBEFORE=<n>
#         -P city_test.cmake
# Each run is preburst_boot's (run_port.cmake), with SCRIPT's presses: preburst_maker's to a character saved, then the
# episode select, the principal's opening message closed balloon by balloon, and a walk, the left stick forward and
# then right. Two runs end at TICKS, after the walk. Each line must show the game's main loop entering phases 1, 10,
# 5, 6 and 14 in that order, the last 14, the offline game, so the run stayed in Pioneer 2 to its end. As
# preburst_boot's, the sound must have mixed loud frames and the screen's draws reached the Ninja kit with none
# dropped, refused, untextured or stale. The two runs' lines must be the same, the last frame's hash included, and so
# must their view, strip, player and card lines. A third run ends at BEFORE, in Pioneer 2 before the walk: its last
# phase must be 14 too, and the player must stand at least 50 units, in x and z, from where the first run's walk ends.
#
# The Ginja models' draws (step 17e) and the player's, whose models the game's proportion blend writes (step 17g),
# reach GX's stubs, so this test does not look for the stubs' lines. It prints every line. When PACKAGE names no file,
# as before `./preburst import` has written one, it prints the line the test's SKIP_REGULAR_EXPRESSION matches and
# returns.
cmake_minimum_required(VERSION 3.25)

foreach(variable IN ITEMS PREBURST_PORT PACKAGE SCRIPT TICKS BEFORE)
    if("${${variable}}" STREQUAL "")
        message(FATAL_ERROR "preburst_city: ${variable} is not set")
    endif()
endforeach()
if(NOT EXISTS "${PACKAGE}")
    message("preburst_city: skipped, no package at ${PACKAGE}: ./preburst import writes it")
    return()
endif()

include("${CMAKE_CURRENT_LIST_DIR}/run_port.cmake")
preburst_run_headless(preburst_city "run 1" "${TICKS}" first first_card errors first_output)
preburst_run_headless(preburst_city "run 2" "${TICKS}" second second_card errors second_output)
preburst_run_headless(preburst_city "the run to ${BEFORE}" "${BEFORE}" before before_card errors before_output)

# The view and player lines that follow each run's line.
foreach(run IN ITEMS first second before)
    string(REGEX MATCH "preburst_view: [^\n]*" ${run}_view "${${run}_output}")
    string(REGEX MATCH "preburst_player: [^\n]*" ${run}_player "${${run}_output}")
    string(REGEX MATCH "preburst_strip: [^\n]*" ${run}_strip "${${run}_output}")
    message("${${run}_view}\n${${run}_strip}\n${${run}_player}")
endforeach()
message("${first_card}")

preburst_check_line(preburst_city "${first}" 1 10 5 6 14)
foreach(run IN ITEMS first before)
    string(REGEX MATCH "${PREBURST_LINE}" matched "${${run}}")
    if(NOT CMAKE_MATCH_8 MATCHES "(^| )14$")
        message(FATAL_ERROR "preburst_city: the run left the offline game, phase 14, before its end:\n${${run}}")
    endif()
endforeach()
foreach(kind IN ITEMS "" _view _strip _player _card)
    if(NOT "${first${kind}}" STREQUAL "${second${kind}}")
        message(FATAL_ERROR "preburst_city: the two runs differ, so the run is not deterministic:\n"
                            "${first${kind}}\n${second${kind}}")
    endif()
endforeach()

# The walk: where the player stands at BEFORE and at the end, in whole units of x and z.
set(position "^preburst_player: (-?[0-9]+)\\.[0-9]+ -?[0-9.]+ (-?[0-9]+)\\.[0-9]+$")
foreach(run IN ITEMS first before)
    if(NOT "${${run}_player}" MATCHES "${position}")
        message(FATAL_ERROR "preburst_city: the run gave no player in slot 0:\n${${run}_player}")
    endif()
    set(${run}_x "${CMAKE_MATCH_1}")
    set(${run}_z "${CMAKE_MATCH_2}")
endforeach()
math(EXPR dx "${first_x} - ${before_x}")
math(EXPR dz "${first_z} - ${before_z}")
math(EXPR distance_squared "${dx} * ${dx} + ${dz} * ${dz}")
if(distance_squared LESS 2500)
    message(FATAL_ERROR "preburst_city: the walk moved the player less than 50 units:\n"
                        "${before_player}\n${first_player}")
endif()
