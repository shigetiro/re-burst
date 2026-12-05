# Runs preburst_port --headless from the package with one player who never joins, on a gamepad and on a keyboard, each
# seated by press and by plug:
#   cmake -DPREBURST_PORT=<preburst_port> -DPACKAGE=<preburst.pkg> -DPAD_SCRIPT=<solo_pad_input.txt>
#         -DKEYBOARD_SCRIPT=<solo_keyboard_input.txt> -DTICKS=<n> -DOUT_DIR=<dir> -P solo_test.cmake
# Each script says `seats press`, and its one device presses nothing to join: its first press is the trial agreement's
# up. Each runs as it is, then as OUT_DIR's copy with `seats plug`, where the device has port 0 from retrace 0. Each
# run's line (run_port.cmake) must show the game's main loop entering phases 1, 10 and 5: the presses took the game
# past the agreement, the time set, the title and its menus, with Start or Return, to the character maker. The press
# run's line must be the plug run's, the last frame's hash included: one player sees the same game either way. All four
# run before the test judges them, so a failure shows every line.
#
# When PACKAGE names no file, as before `./preburst import` has written one, it prints the line the test's
# SKIP_REGULAR_EXPRESSION matches and returns.
cmake_minimum_required(VERSION 3.25)

foreach(variable IN ITEMS PREBURST_PORT PACKAGE PAD_SCRIPT KEYBOARD_SCRIPT TICKS OUT_DIR)
    if("${${variable}}" STREQUAL "")
        message(FATAL_ERROR "preburst_solo: ${variable} is not set")
    endif()
endforeach()
if(NOT EXISTS "${PACKAGE}")
    message("preburst_solo: skipped, no package at ${PACKAGE}: ./preburst import writes it")
    return()
endif()

include("${CMAKE_CURRENT_LIST_DIR}/run_port.cmake")
file(REMOVE_RECURSE "${OUT_DIR}")
file(MAKE_DIRECTORY "${OUT_DIR}")
foreach(device IN ITEMS pad keyboard)
    string(TOUPPER "${device}" upper)
    set(press_script "${${upper}_SCRIPT}")
    file(READ "${press_script}" text)
    string(REGEX REPLACE "(^|\n)seats press\n" "\\1seats plug\n" plugged "${text}")
    if(plugged STREQUAL text)
        message(FATAL_ERROR "preburst_solo: ${press_script} has no `seats press` line")
    endif()
    set(plug_script "${OUT_DIR}/${device}_plug.txt")
    file(WRITE "${plug_script}" "${plugged}")

    set(SCRIPT "${press_script}")
    preburst_run_headless(preburst_solo "${device} by press" "${TICKS}" ${device}_press card errors)
    set(SCRIPT "${plug_script}")
    preburst_run_headless(preburst_solo "${device} by plug" "${TICKS}" ${device}_plug card errors)
endforeach()
foreach(device IN ITEMS pad keyboard)
    if(NOT "${${device}_press}" STREQUAL "${${device}_plug}")
        preburst_fail("preburst_solo: the ${device} by press played another game than by plug:\n"
                      "press: ${${device}_press}\nplug:  ${${device}_plug}")
    endif()
    preburst_check_line(preburst_solo "${${device}_plug}" 1 10 5)
    message("preburst_solo: the ${device} by press and by plug: the same line")
endforeach()
