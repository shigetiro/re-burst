# Runs preburst_port --headless from the package through the character maker to a character saved:
#   cmake -DPREBURST_PORT=<preburst_port> -DPACKAGE=<preburst.pkg> -DSCRIPT=<menus_input.txt> -DTICKS=<n> -DBEFORE=<n>
#         -P maker_test.cmake
# Each run is preburst_boot's (run_port.cmake), with SCRIPT's presses: the title, the offline game, a new character, its
# class, a head, a name, and the confirmation, which saves it to the card in slot A, the card in memory. The class is
# HUcaseal, whose shape samples need override/load_creation_shape_rel.cpp: without it, the run crashes in the maker. Two
# runs end at TICKS, after the save. Each line must show the game's main loop entering phases 1, 10, 5 and 6 in that
# order: the logos; the boot's scenes and the title's menus; the main menu's scene, where the character select and the
# maker run (init_char_create_scene); and the episode select (init_story_select_phase), which the game opens once the
# character is saved. As preburst_boot's, the sound must have mixed loud frames and the screen's draws reached the Ninja
# kit with none dropped, refused, untextured or stale, and some of them, the menus' strings, marked as text. The two
# runs' lines must be the same, the last frame's hash included, and so must their card lines. A third run ends at
# BEFORE, between the class's confirmation and the character's: its card's PSO_CHARACTER must have other bytes and an
# earlier time than the first run's, and every other file must be the same, so the character's confirmation saved it.
#
# No draw, texture or draw state call of the two runs may have reached GX's stubs (preburst_check_stubs), the maker's
# preview included: its proportion blend's models draw as a morph of its samples on the kit (preburst_models_shaped,
# step 17g). It prints every line. When PACKAGE names no file, as before `./preburst import` has written one, it prints
# the line the test's SKIP_REGULAR_EXPRESSION matches and returns.
cmake_minimum_required(VERSION 3.25)

foreach(variable IN ITEMS PREBURST_PORT PACKAGE SCRIPT TICKS BEFORE)
    if("${${variable}}" STREQUAL "")
        message(FATAL_ERROR "preburst_maker: ${variable} is not set")
    endif()
endforeach()
if(NOT EXISTS "${PACKAGE}")
    message("preburst_maker: skipped, no package at ${PACKAGE}: ./preburst import writes it")
    return()
endif()

include("${CMAKE_CURRENT_LIST_DIR}/run_port.cmake")
preburst_run_headless(preburst_maker "run 1" "${TICKS}" first first_card errors)
preburst_check_stubs(preburst_maker "run 1" "${errors}")
preburst_run_headless(preburst_maker "run 2" "${TICKS}" second second_card errors)
preburst_check_stubs(preburst_maker "run 2" "${errors}")
preburst_run_headless(preburst_maker "the run to ${BEFORE}" "${BEFORE}" before before_card errors)
message("${first_card}\n${before_card}")

preburst_check_line(preburst_maker "${first}" 1 10 5 6)
# The menus' strings reach the kit marked as text (preburst_draw_text).
string(REGEX MATCH "${PREBURST_LINE}" matched "${first}")
if(NOT CMAKE_MATCH_6 GREATER 0)
    message(FATAL_ERROR "preburst_maker: no draw reached the Ninja kit marked as text:\n${first}")
endif()
if(NOT first STREQUAL second)
    message(FATAL_ERROR
            "preburst_maker: the two runs' lines differ, so the run is not deterministic:\n${first}\n${second}")
endif()
if(NOT first_card STREQUAL second_card)
    message(FATAL_ERROR "preburst_maker: the two runs' cards differ, so the run is not deterministic:\n"
                        "${first_card}\n${second_card}")
endif()

# The character file in each card line: its time and hash, and the line without it.
set(character " PSO_CHARACTER [0-9]+ ([0-9]+) ([0-9a-f]+)")
foreach(card IN ITEMS first_card before_card)
    if(NOT "${${card}}" MATCHES "${character}")
        message(FATAL_ERROR "preburst_maker: the card holds no PSO_CHARACTER:\n${${card}}")
    endif()
    set(${card}_time "${CMAKE_MATCH_1}")
    set(${card}_hash "${CMAKE_MATCH_2}")
    string(REGEX REPLACE "${character}" "" ${card}_rest "${${card}}")
endforeach()
if(first_card_hash STREQUAL before_card_hash OR NOT first_card_time GREATER before_card_time)
    message(FATAL_ERROR "preburst_maker: the character's confirmation saved nothing to PSO_CHARACTER:\n"
                        "${first_card}\n${before_card}")
endif()
if(NOT first_card_rest STREQUAL before_card_rest)
    message(FATAL_ERROR "preburst_maker: the character's confirmation changed other files than PSO_CHARACTER:\n"
                        "${first_card}\n${before_card}")
endif()
