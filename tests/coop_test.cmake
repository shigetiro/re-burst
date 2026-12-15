# Runs preburst_port --headless end-to-end for 2P, 3P, or 4P Multi Mode:
#   cmake -DNAME=<test> -DPREBURST_PORT=<preburst_port> -DPACKAGE=<preburst.pkg> -DSCRIPT=<coop_input.txt>
#         -DPLAYERS=<2|3|4> -DPIONEER2_TICKS=<n> -DGAMEPLAY_TICKS=<n> -DTICKS=<n> -P coop_test.cmake
# Verifies:
#   1. Organic Multi Mode arrival in Pioneer 2 (phase 14, floor 0) with PLAYERS active slots in player_slot_table.
#   2. Forest 1 gameplay (phase 14, floor 1) with PLAYERS active slots and distinct positions across all players.
#   3. Full deterministic flow through movement, attacks, split-screen radar, simultaneous player menus, and Save & Quit
#      (TAdMultiSaveGC, phase 7), verifying --check-models (0 unreported writes), zero dropped/refused/untextured/stale/
#      unbound draws, byte-identical determinism across two runs, and PSO_CHARACTER updated on save.
cmake_minimum_required(VERSION 3.25)

foreach(variable IN ITEMS NAME PREBURST_PORT PACKAGE SCRIPT PLAYERS PIONEER2_TICKS GAMEPLAY_TICKS TICKS)
    if("${${variable}}" STREQUAL "")
        message(FATAL_ERROR "coop_test: ${variable} is not set")
    endif()
endforeach()
if(NOT EXISTS "${PACKAGE}")
    message("${NAME}: skipped, no package at ${PACKAGE}: ./preburst import writes it")
    return()
endif()

include("${CMAKE_CURRENT_LIST_DIR}/run_port.cmake")

# 1. Organic Pioneer 2 arrival (floor 0, no --start-floor).
preburst_run_headless(${NAME} "pioneer2" "${PIONEER2_TICKS}" p2_line p2_card p2_errors p2_output)
string(REGEX MATCH "preburst_players: [^\n]*" p2_players "${p2_output}")
string(REGEX MATCH "preburst_items: [^\n]*" p2_items "${p2_output}")
message("pioneer2: ${p2_players}")
preburst_check_line(${NAME} "${p2_line}" 1 10 3 5 6 14)
if(NOT p2_players MATCHES "^preburst_players: ${PLAYERS} ")
    preburst_fail("${NAME}: Pioneer 2 did not have ${PLAYERS} active players:\n${p2_players}\n${p2_output}")
endif()
if(NOT p2_items MATCHES "^preburst_items: floor 0 ")
    preburst_fail("${NAME}: Pioneer 2 run was not on floor 0:\n${p2_items}")
endif()

# 2. Forest 1 gameplay checkpoint (floor 1, before quit/save).
set(PREBURST_RUN_ARGS --start-floor 1:1)
preburst_run_headless(${NAME} "gameplay" "${GAMEPLAY_TICKS}" gp_line gp_card gp_errors gp_output)
string(REGEX MATCH "preburst_players: [^\n]*" gp_players "${gp_output}")
string(REGEX MATCH "preburst_items: [^\n]*" gp_items "${gp_output}")
message("gameplay: ${gp_players}\n${gp_card}")
preburst_check_line(${NAME} "${gp_line}" 1 10 3 5 6 14)
if(NOT gp_players MATCHES "^preburst_players: ${PLAYERS} ")
    preburst_fail("${NAME}: Forest 1 gameplay did not have ${PLAYERS} active players:\n${gp_players}\n${gp_output}")
endif()
if(NOT gp_items MATCHES "^preburst_items: floor 1 ")
    preburst_fail("${NAME}: Forest 1 gameplay run was not on floor 1:\n${gp_items}")
endif()
if(NOT gp_card MATCHES "PSO_CHARACTER ([0-9]+) ([0-9]+) ([0-9a-f]+)")
    preburst_fail("${NAME}: Forest 1 gameplay card line lacks PSO_CHARACTER:\n${gp_card}")
endif()
set(before_save_hash "${CMAKE_MATCH_3}")

# 3. Full run through simultaneous menus and Save & Quit (TAdMultiSaveGC, phase 7), twice for determinism.
set(PREBURST_RUN_ARGS --start-floor 1:1 --check-models)
preburst_run_headless(${NAME} "run 1" "${TICKS}" first first_card first_errors first_output)
if(NOT first_output MATCHES "preburst_model_check: draws [1-9][0-9]* [^\n]* unreported 0 [^\n]*")
    preburst_fail("${NAME}: run 1 checked no bound model's bytes or found unreported writes:\n${first_output}")
endif()
message("run 1: ${CMAKE_MATCH_0}")

set(PREBURST_RUN_ARGS --start-floor 1:1)
preburst_run_headless(${NAME} "run 2" "${TICKS}" second second_card second_errors second_output)
unset(PREBURST_RUN_ARGS)

foreach(run IN ITEMS first second)
    string(REGEX MATCH "preburst_view: [^\n]*" ${run}_view "${${run}_output}")
    string(REGEX MATCH "preburst_strip: [^\n]*" ${run}_strip "${${run}_output}")
    message("${run}: ${${run}_view}")
endforeach()
message("saved: ${first_card}")

preburst_check_line(${NAME} "${first}" 1 10 3 5 6 14 7)
string(REGEX MATCH "${PREBURST_LINE}" matched "${first}")
set(first_counts "${CMAKE_MATCH_7}")
set(first_phases "${CMAKE_MATCH_8}")
if(NOT first_counts MATCHES "unbound 0$")
    preburst_fail("${NAME}: run 1 had unbound model draws:\n${first}")
endif()
if(NOT first_phases MATCHES "(^| )7$")
    preburst_fail("${NAME}: run 1 did not finish in Multi Mode save, phase 7:\n${first}")
endif()
foreach(kind IN ITEMS "" _view _strip _card)
    if(NOT "${first${kind}}" STREQUAL "${second${kind}}")
        preburst_fail("${NAME}: the two runs differ, so co-op is not deterministic:\n"
                      "${first${kind}}\n${second${kind}}")
    endif()
endforeach()
if(NOT first_card MATCHES "PSO_CHARACTER ([0-9]+) ([0-9]+) ([0-9a-f]+)")
    preburst_fail("${NAME}: saved card line lacks PSO_CHARACTER:\n${first_card}")
endif()
set(after_save_hash "${CMAKE_MATCH_3}")
if(after_save_hash STREQUAL before_save_hash)
    preburst_fail("${NAME}: PSO_CHARACTER did not change after Multi Mode End Game save:\n"
                  "before: ${gp_card}\nafter:  ${first_card}")
endif()
message("${NAME}: ok (${PLAYERS}P Pioneer 2 -> Forest 1 -> menus -> save ${before_save_hash} -> ${after_save_hash})")
