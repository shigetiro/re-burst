# Runs preburst_port --headless from the package into Pioneer 2 and opens the chat's windows and the main menu there:
#   cmake -DPREBURST_PORT=<preburst_port> -DPACKAGE=<preburst.pkg> -DCITY_SCRIPT=<city_input.txt>
#         -DSCRIPT=<chat_input.txt> -DOUT_DIR=<dir> -DTICKS=<n> -P chat_test.cmake
# The presses are CITY_SCRIPT's, to Pioneer 2 and its walk, then SCRIPT's, joined in OUT_DIR/chat_input.txt: the chat
# opened on its soft keyboard, its word select, its symbol chat and its soft keyboard again, the chat closed, and the
# main menu opened and closed. The word select's window placement is a TWindowPlacement the window reads as a
# WindowDescriptor, whose layout pointer the host's layout moved (sonarlib's layout pass, `punned`), and a run that
# opened it crashed in init_window_layout_entries.
#
# Two runs end at TICKS. Each must exit 0 with its lines, as preburst_boot's (run_port.cmake), and its line must show
# the game's main loop entering phases 1, 10, 5, 6 and 14 in that order, the last 14, so the run stayed in Pioneer 2
# to its end. The two runs' lines must be the same, the last frame's hash included, and so must their card lines. A
# third run, CITY_SCRIPT's presses alone to TICKS, must draw fewer texts than the first: the windows drew theirs.
# When PACKAGE names no file, as before `./preburst import` has written one, it prints the line the test's
# SKIP_REGULAR_EXPRESSION matches and returns.
cmake_minimum_required(VERSION 3.25)

foreach(variable IN ITEMS PREBURST_PORT PACKAGE CITY_SCRIPT SCRIPT OUT_DIR TICKS)
    if("${${variable}}" STREQUAL "")
        message(FATAL_ERROR "preburst_chat: ${variable} is not set")
    endif()
endforeach()
if(NOT EXISTS "${PACKAGE}")
    message("preburst_chat: skipped, no package at ${PACKAGE}: ./preburst import writes it")
    return()
endif()

file(READ "${CITY_SCRIPT}" city)
file(READ "${SCRIPT}" chat)
file(MAKE_DIRECTORY "${OUT_DIR}")
file(WRITE "${OUT_DIR}/chat_input.txt" "${city}${chat}")
set(chat_script "${OUT_DIR}/chat_input.txt")

include("${CMAKE_CURRENT_LIST_DIR}/run_port.cmake")
set(SCRIPT "${chat_script}")
preburst_run_headless(preburst_chat "run 1" "${TICKS}" first first_card errors)
preburst_run_headless(preburst_chat "run 2" "${TICKS}" second second_card errors)
set(SCRIPT "${CITY_SCRIPT}")
preburst_run_headless(preburst_chat "the walk alone" "${TICKS}" walk walk_card errors)

preburst_check_line(preburst_chat "${first}" 1 10 5 6 14)
string(REGEX MATCH "${PREBURST_LINE}" matched "${first}")
set(first_text "${CMAKE_MATCH_6}")
if(NOT CMAKE_MATCH_8 MATCHES "(^| )14$")
    message(FATAL_ERROR "preburst_chat: the run left the offline game, phase 14, before its end:\n${first}")
endif()
foreach(kind IN ITEMS "" _card)
    if(NOT "${first${kind}}" STREQUAL "${second${kind}}")
        message(FATAL_ERROR "preburst_chat: the two runs differ, so the run is not deterministic:\n"
                            "${first${kind}}\n${second${kind}}")
    endif()
endforeach()
string(REGEX MATCH "${PREBURST_LINE}" matched "${walk}")
if(NOT first_text GREATER CMAKE_MATCH_6)
    message(FATAL_ERROR "preburst_chat: the chat's and the menu's presses drew no more texts than the walk alone, "
                        "${first_text} and ${CMAKE_MATCH_6}, so their windows did not open:\n${first}\n${walk}")
endif()
message("preburst_chat: texts ${first_text}, the walk alone ${CMAKE_MATCH_6}")
