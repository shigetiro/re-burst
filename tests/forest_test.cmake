# Runs preburst_port --headless from the package into Forest 1, offline, through its first room's fight and back to
# Pioneer 2, through the item pack there, and through End game's save:
#   cmake -DPREBURST_PORT=<preburst_port> -DPACKAGE=<preburst.pkg> -DSCRIPT=<forest_fight_input.txt> -DTICKS=<n>
#         -DAFTER=<n> -DMIDDLE=<n> -DBEFORE=<n> -P forest_test.cmake
# Each run is preburst_boot's (run_port.cmake), with SCRIPT's presses: tests/forest_input.txt's to Forest 1 with a new
# HUcaseal, then the presses a driver chose from the game's state as it ran (tests/forest_fight_input.txt says how):
# the walk to the first room, the room's enemies of the Rappy and the Booma kind attacked with the starting saber's A
# and killed, a Monomate used with B when the HP fell low, the Handgun one of them dropped picked up, the walk back to
# the area's start, two boxes there broken and the second's meseta picked up, and A on the warp there to Pioneer 2.
# Then, in Pioneer 2, the main menu's item pack: the Handgun equipped, which takes the starting saber off, the Frame
# taken off, a Monofluid used, which the game refuses (a HUcaseal has no TP), and a Monofluid fed to the mag; then the
# main menu's End game and YES, which saves the character to the card in slot A and goes to the character select and
# from it to the time set scene (TAdTimeSetGC), which checks the card.
#
# Two runs end at TICKS, in the time set scene. Each line must show the game's main loop entering phases 1, 10, 5, 6,
# 14, 18 and 9 in that order, 14 the offline game, 18 the character select, 9 the time set scene, and end in 9. As
# preburst_boot's, the sound must have mixed loud frames and the screen's draws reached the Ninja kit with none dropped,
# refused, untextured or stale. The two runs' lines must be the same, the last frame's hash included, and so must their
# view, player, items and card lines: a headless run follows its presses alone, not the host's load or its clock. The
# first run has --check-models, which ends a run with exit 1 when a bound model's bytes changed without a seam's report
# (seam/model_check.cpp), and the second has not, so their lines being the same shows the check changes nothing the game
# does. A third run ends at AFTER, in Pioneer 2 after the item pack, before End game; a fourth at MIDDLE, in Pioneer 2
# after the warp, before the item pack; a fifth at BEFORE, in Forest 1 short of the room's enemies, before the fight.
# Those three must end in phase 14.
#
# From the run to BEFORE's items line (adapter/preburst_port.c, report_items) to the run to MIDDLE's: the floor goes
# from 1, Forest 1, to 0, Pioneer 2; the experience rises, as only a kill gives it; the meseta rises, as only a pickup
# gives it offline; the inventory holds a weapon or an armor it did not, picked up; and the Monomates' count falls, a
# Monomate used. A fight needs the overrides of the enemies' and the grass's trails (TObjEneBeast_update_attack_trail
# and the seven like it) and of the item registry's moves (TItem_insert_sorted_by_id and TItem_unregister_item): on
# the head they were found on, a Booma's attack ended the GCC build's run at the stack's guard without the first, and
# a drop put into the registry ended it with a fault in insert_sorted_by_id without the second.
#
# From the run to MIDDLE's items line to AFTER's: the floor, the experience, the meseta and the items' count stay; the
# starting saber, equipped at MIDDLE, is not at AFTER, and another weapon is; the Frame, equipped at MIDDLE, is not at
# AFTER; the mag, equipped at both, holds other data, fed; and the Monofluids' count falls by one. The Clang build
# failed here, its mag not fed, while the mag's menu read is_mag_full's bool as a word and grayed its feed entry out
# (override/TWindowSubMag_create_action_menu.cpp): the two compilers' builds must give the same game. The card's
# PSO_CHARACTER at AFTER is the one saved at the character's creation; at TICKS it must have changed, End game's save.
#
# It does not look for GX's stubs in the runs' stderr (preburst_check_stubs): the draws are left to their tests. It
# prints every line. When PACKAGE names no file, as before `./preburst import` has written one, it prints the line the
# test's SKIP_REGULAR_EXPRESSION matches and returns.
#
# The presses are fixed, recorded on the package the importer wrote then, so a failure's text says so when PACKAGE is
# older than the preburst-import built beside PREBURST_PORT (run_port.cmake, preburst_fail): import again before
# reading it. When a change moves a frame or a position, in the game, in sonarlib or in what the importer writes, the
# presses miss on a fresh package too, and `./preburst record-forest` records them again (tests/record_forest.py),
# printing the ticks for TICKS, AFTER, MIDDLE and BEFORE.
cmake_minimum_required(VERSION 3.25)

foreach(variable IN ITEMS PREBURST_PORT PACKAGE SCRIPT TICKS AFTER MIDDLE BEFORE)
    if("${${variable}}" STREQUAL "")
        message(FATAL_ERROR "preburst_forest: ${variable} is not set")
    endif()
endforeach()
if(NOT EXISTS "${PACKAGE}")
    message("preburst_forest: skipped, no package at ${PACKAGE}: ./preburst import writes it")
    return()
endif()

include("${CMAKE_CURRENT_LIST_DIR}/run_port.cmake")
set(PREBURST_RUN_ARGS --check-models)
preburst_run_headless(preburst_forest "run 1" "${TICKS}" first first_card errors first_output)
unset(PREBURST_RUN_ARGS)
if(NOT first_output MATCHES "preburst_model_check: draws [1-9][0-9]* [^\n]* unreported 0 [^\n]*")
    message(FATAL_ERROR "preburst_forest: run 1 checked no bound model's bytes:\n${first_output}")
endif()
message("${CMAKE_MATCH_0}")
preburst_run_headless(preburst_forest "run 2" "${TICKS}" second second_card errors second_output)
preburst_run_headless(preburst_forest "the run to ${AFTER}" "${AFTER}" after after_card errors after_output)
preburst_run_headless(preburst_forest "the run to ${MIDDLE}" "${MIDDLE}" middle middle_card errors middle_output)
preburst_run_headless(preburst_forest "the run to ${BEFORE}" "${BEFORE}" before before_card errors before_output)

# The view, player and items lines that follow each run's line.
foreach(run IN ITEMS first second after middle before)
    string(REGEX MATCH "preburst_view: [^\n]*" ${run}_view "${${run}_output}")
    string(REGEX MATCH "preburst_player: [^\n]*" ${run}_player "${${run}_output}")
    string(REGEX MATCH "preburst_items: [^\n]*" ${run}_items "${${run}_output}")
    message("${${run}_view}\n${${run}_player}\n${${run}_items}")
endforeach()
message("${after_card}\n${first_card}")

preburst_check_line(preburst_forest "${first}" 1 10 5 6 14 18 9)
preburst_check_line(preburst_forest "${after}" 1 10 5 6 14)
string(REGEX MATCH "${PREBURST_LINE}" matched "${first}")
if(NOT CMAKE_MATCH_8 MATCHES "(^| )9$")
    preburst_fail("preburst_forest: the run did not end in the time set scene, phase 9:\n${first}")
endif()
foreach(run IN ITEMS after middle before)
    string(REGEX MATCH "${PREBURST_LINE}" matched "${${run}}")
    if(NOT CMAKE_MATCH_8 MATCHES "(^| )14$")
        preburst_fail("preburst_forest: the run left the offline game, phase 14, before its end:\n${${run}}")
    endif()
endforeach()
foreach(kind IN ITEMS "" _view _player _items _card)
    if(NOT "${first${kind}}" STREQUAL "${second${kind}}")
        preburst_fail("preburst_forest: the two runs differ, so the run is not deterministic:\n"
                      "${first${kind}}\n${second${kind}}")
    endif()
endforeach()

# What the player has before the fight, after it and after the item pack: the floor, experience, meseta, the
# inventory's count and its items, each "<data1>:<data2>" with "*" when equipped. An item whose data1 begins 03 00 00
# is a Monomate and 03 01 00 a Monofluid, each with its count in its sixth byte; 00 a weapon, 00 01 00 the starting
# saber's kind; 01 an armor, 01 01 a Frame; 02 a mag. <run>_gear is the run's weapons and armors, equipped or not.
set(items "^preburst_items: floor ([0-9]+) hp [0-9]+/[0-9]+ tp [0-9]+/[0-9]+ level [0-9]+ exp ([0-9]+) ")
string(APPEND items "meseta ([0-9]+) items ([0-9]+) (.*)$")
set(saber "000100000000000000000000:00000000")
set(frame "010100000000000000000000:00000000")
foreach(run IN ITEMS after middle before)
    if(NOT "${${run}_items}" MATCHES "${items}")
        preburst_fail("preburst_forest: the run gave no items line for the player in slot 0:\n${${run}_items}")
    endif()
    set(${run}_floor "${CMAKE_MATCH_1}")
    set(${run}_exp "${CMAKE_MATCH_2}")
    set(${run}_meseta "${CMAKE_MATCH_3}")
    set(${run}_count "${CMAKE_MATCH_4}")
    set(${run}_list "${CMAKE_MATCH_5}")
    string(REPLACE " " ";" ${run}_list "${${run}_list}")
    set(${run}_monomates 0)
    set(${run}_monofluids 0)
    set(${run}_mag "")
    set(${run}_other_weapon 0)
    set(${run}_gear "")
    foreach(item IN LISTS ${run}_list)
        if(item MATCHES "^(0[01][0-9a-f:]+)\\*?$")
            list(APPEND ${run}_gear "${CMAKE_MATCH_1}")
        endif()
        if(item MATCHES "^0300000000([0-9a-f][0-9a-f])")
            math(EXPR ${run}_monomates "0x${CMAKE_MATCH_1}")
        elseif(item MATCHES "^0301000000([0-9a-f][0-9a-f])")
            math(EXPR ${run}_monofluids "0x${CMAKE_MATCH_1}")
        elseif(item MATCHES "^02[0-9a-f:]+\\*$")
            set(${run}_mag "${item}")
        elseif(item MATCHES "^00[0-9a-f:]+\\*$" AND NOT item STREQUAL "${saber}*")
            set(${run}_other_weapon 1)
        endif()
    endforeach()
endforeach()
if(NOT before_floor EQUAL 1 OR NOT middle_floor EQUAL 0 OR NOT after_floor EQUAL 0)
    preburst_fail("preburst_forest: the run was not in Forest 1 (floor 1) before the fight and in Pioneer 2 "
                  "(floor 0) after it and after the item pack:\n${before_items}\n${middle_items}\n${after_items}")
endif()
if(NOT middle_exp GREATER before_exp)
    preburst_fail("preburst_forest: the fight gave no experience, so no enemy was killed:\n${before_items}\n"
                  "${middle_items}")
endif()
set(picked 0)
foreach(item IN LISTS middle_gear)
    if(NOT item IN_LIST before_gear)
        set(picked 1)
    endif()
endforeach()
if(NOT middle_meseta GREATER before_meseta OR NOT picked)
    preburst_fail("preburst_forest: no meseta or no item was picked up:\n${before_items}\n${middle_items}")
endif()
if(NOT middle_monomates LESS before_monomates)
    preburst_fail("preburst_forest: no Monomate was used:\n${before_items}\n${middle_items}")
endif()

# The item pack, then End game's save.
if(NOT after_exp EQUAL middle_exp OR NOT after_meseta EQUAL middle_meseta OR NOT after_count EQUAL middle_count)
    preburst_fail("preburst_forest: the experience, the meseta or the items' count changed in the item pack:\n"
                  "${middle_items}\n${after_items}")
endif()
if(NOT "${saber}*" IN_LIST middle_list OR NOT saber IN_LIST after_list OR NOT after_other_weapon)
    preburst_fail("preburst_forest: the starting saber was not taken off for another weapon:\n${middle_items}\n"
                  "${after_items}")
endif()
if(NOT "${frame}*" IN_LIST middle_list OR NOT frame IN_LIST after_list)
    preburst_fail("preburst_forest: the Frame was not taken off:\n${middle_items}\n${after_items}")
endif()
math(EXPR fed "${middle_monofluids} - 1")
if(middle_mag STREQUAL "" OR after_mag STREQUAL "" OR after_mag STREQUAL middle_mag OR NOT after_monofluids EQUAL fed)
    preburst_fail("preburst_forest: the mag was not fed a Monofluid:\n${middle_items}\n${after_items}")
endif()
foreach(run IN ITEMS first after)
    if(NOT "${${run}_card}" MATCHES " PSO_CHARACTER ([0-9]+ [0-9]+ [0-9a-f]+)")
        preburst_fail("preburst_forest: the card in slot A holds no character:\n${${run}_card}")
    endif()
    set(${run}_character "${CMAKE_MATCH_1}")
endforeach()
if(first_character STREQUAL after_character)
    preburst_fail("preburst_forest: End game saved no character to the card:\n${after_card}\n${first_card}")
endif()
