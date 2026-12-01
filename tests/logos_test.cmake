# Runs preburst_port --headless from the package three times to the same tick, past the boot's logos:
#   cmake -DPREBURST_PORT=<preburst_port> -DPACKAGE=<preburst.pkg> -DTESTS=<this folder> -DTICKS=<n>
#         -P logos_test.cmake
# Each run is the game's boot to the limit's tick (run_port.cmake). The console's, with boot_input.txt's presses, must
# show the game's main loop entering phases 1 and 10 (the logos; the boot's scenes, the agreement, the time set and the
# title) and not yet 3, the opening movie the title plays once it has waited. The one with logos_off_input.txt's
# presses, Start or A at each logo with port.skip_logos off (seam/logos.cpp), must be the console's run to the frame:
# its line, the last frame's hash included, and its card line the same. The one with logos_input.txt's, the same
# presses at the logos with the setting on, as by default, must have entered phase 3 too: each logo ended at its
# press, two of them in their fade-ins, so the title came sooner and had waited its time by then. Each must draw
# everything it drew textured, from current texels, with nothing dropped (preburst_check_line), so no screen started
# before what it draws was loaded, and must reach none of GX's stubs.
#
# It prints the three lines. When PACKAGE names no file, as before `./preburst import` has written one, it prints the
# line the test's SKIP_REGULAR_EXPRESSION matches and returns.
cmake_minimum_required(VERSION 3.25)

foreach(variable IN ITEMS PREBURST_PORT PACKAGE TESTS TICKS)
    if("${${variable}}" STREQUAL "")
        message(FATAL_ERROR "preburst_logos: ${variable} is not set")
    endif()
endforeach()
if(NOT EXISTS "${PACKAGE}")
    message("preburst_logos: skipped, no package at ${PACKAGE}: ./preburst import writes it")
    return()
endif()

include("${CMAKE_CURRENT_LIST_DIR}/run_port.cmake")
set(SCRIPT "${TESTS}/boot_input.txt")
preburst_run_headless(preburst_logos "the console's" "${TICKS}" console console_card errors)
preburst_check_stubs(preburst_logos "the console's" "${errors}")
set(SCRIPT "${TESTS}/logos_off_input.txt")
preburst_run_headless(preburst_logos "the setting off" "${TICKS}" off off_card errors)
preburst_check_stubs(preburst_logos "the setting off" "${errors}")
set(SCRIPT "${TESTS}/logos_input.txt")
preburst_run_headless(preburst_logos "the setting on" "${TICKS}" on on_card errors)
preburst_check_stubs(preburst_logos "the setting on" "${errors}")

preburst_check_line(preburst_logos "${console}" 1 10)
string(REGEX MATCH "${PREBURST_LINE}" matched "${console}")
string(REPLACE " " ";" phases "${CMAKE_MATCH_8}")
if(3 IN_LIST phases)
    preburst_fail("preburst_logos: the console's run entered the opening movie's phase 3 by tick ${TICKS}, so the run "
                  "with the setting on cannot show that it comes sooner; TICKS must be earlier:\n${console}")
endif()
if(NOT off STREQUAL console OR NOT off_card STREQUAL console_card)
    preburst_fail("preburst_logos: with port.skip_logos off, the presses at the logos changed the run, which must be "
                  "the console's:\n${console}\n${off}\n${console_card}\n${off_card}")
endif()
preburst_check_line(preburst_logos "${on}" 1 10 3)
