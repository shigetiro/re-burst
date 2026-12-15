# Verifies single-device (`seats shared`, 1 Keyboard only) Multi Mode behavior:
#   1. Entering Multi Mode with only 1 device does NOT freeze P1: P1 scrolls, creates a character, cancels with Escape,
#      backs out with Backspace to Game Mode Select, and enters Single Mode Pioneer 2 with that character.
#   2. Hot-plugging a Gamepad live while P1 waits in Multi Mode auto-splits and unlocks P2 live into 2P Pioneer 2.
cmake_minimum_required(VERSION 3.25)

foreach(variable IN ITEMS NAME PREBURST_PORT PACKAGE SINGLE_SCRIPT HOTPLUG_SCRIPT SINGLE_TICKS HOTPLUG_TICKS)
    if("${${variable}}" STREQUAL "")
        message(FATAL_ERROR "coop_single_device_test: ${variable} is not set")
    endif()
endforeach()
if(NOT EXISTS "${PACKAGE}")
    message("${NAME}: skipped, no package at ${PACKAGE}: ./preburst import writes it")
    return()
endif()

include("${CMAKE_CURRENT_LIST_DIR}/run_port.cmake")

# 1. Single keyboard only: browse & create in Multi Mode -> Escape cancel -> Backspace back-out -> Single Mode Pioneer 2.
set(SCRIPT "${SINGLE_SCRIPT}")
preburst_run_headless(${NAME} "single-device" "${SINGLE_TICKS}" s_line s_card s_errors s_output)
string(REGEX MATCH "preburst_player: [^\n]*" s_player "${s_output}")
string(REGEX MATCH "preburst_items: [^\n]*" s_items "${s_output}")
message("single-device: ${s_player} | ${s_items}")
preburst_check_line(${NAME} "${s_line}" 1 10 3 5 6 14)
if(NOT s_player MATCHES "^preburst_player: -?[0-9]+\\.[0-9]+ ")
    preburst_fail("${NAME}: single-device back-out into Single Mode did not reach 1P Pioneer 2:\n${s_player}\n${s_output}")
endif()
if(NOT s_items MATCHES "^preburst_items: floor 0 ")
    preburst_fail("${NAME}: single-device run was not on Pioneer 2 (floor 0):\n${s_items}")
endif()
if(NOT s_card MATCHES "PSO_CHARACTER ([0-9]+) ([0-9]+) ([0-9a-f]+)")
    preburst_fail("${NAME}: single-device character creation in Multi Mode did not write PSO_CHARACTER:\n${s_card}")
endif()

# 2. Single keyboard only -> P1 creates character -> live Gamepad hot-plug -> auto-split -> P2 unlocks -> 2P Pioneer 2.
set(SCRIPT "${HOTPLUG_SCRIPT}")
preburst_run_headless(${NAME} "hotplug" "${HOTPLUG_TICKS}" h_line h_card h_errors h_output)
string(REGEX MATCH "preburst_players: [^\n]*" h_players "${h_output}")
string(REGEX MATCH "preburst_items: [^\n]*" h_items "${h_output}")
message("hotplug: ${h_players} | ${h_items}")
preburst_check_line(${NAME} "${h_line}" 1 10 3 5 6 14)
if(NOT h_errors MATCHES "Multi Mode: Keyboard is Player 1, Controller is Player 2")
    preburst_fail("${NAME}: live hot-plug in Multi Mode did not auto-split Gamepad to Player 2:\n${h_errors}")
endif()
if(NOT h_players MATCHES "^preburst_players: 2 ")
    preburst_fail("${NAME}: live hot-plug did not reach 2P Pioneer 2:\n${h_players}\n${h_output}")
endif()
if(NOT h_items MATCHES "^preburst_items: floor 0 ")
    preburst_fail("${NAME}: live hot-plug run was not on Pioneer 2 (floor 0):\n${h_items}")
endif()
message("${NAME}: ok (1P Multi Mode browse/create/back-out + live hot-plug 2P Pioneer 2)")
