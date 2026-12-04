# Runs preburst_port --headless from the package into Pioneer 2 of an episode and asks the game for one of its floors
# by --start-floor (adapter/preburst_port.c, seam/floor.cpp), then stands there:
#   cmake -DNAME=<test> -DPREBURST_PORT=<preburst_port> -DPACKAGE=<preburst.pkg> -DSCRIPT=<episode<n>_input.txt>
#         -DTICKS=<n> -DFLOOR=<episode>:<floor> -DAREA=<area> -P floor_test.cmake
# Each run is preburst_city's (run_port.cmake), with SCRIPT's presses to the episode select and its entry, no press
# after it, and --start-floor FLOOR, --models-report and --check-models. Two runs end at TICKS. Each line must show the
# game's main loop entering phases 1, 10, 5, 6 and 14 in that order, the last 14, the offline game, the sound and the
# screen's draws as preburst_city's must, and its floor line the episode and floor of FLOOR, the area AREA
# (floor_map_registry's), the ask and an arrival on the floor; its models' lines must show no entry that failed to read
# and no draw of a model no load bound: unbound 0; its models' check no byte of a bound model changed without a seam's
# report (seam/model_check.cpp): unreported 0; no write a seam took that its draw does not follow as the console's:
# unresolved_writes 0, pair_unfollowed 0 and unfollowed_writes 0; and its kits' lines no draw the Ninja kit failed and
# no blend that could not be made, which is what a model bound past the renderer's capacities gives
# (adapter/preburst_port.c, sl_render_desc): failures 0, shape_failures 0 and shape_motion_failures 0, a shape motion
# whose tree's morph could not be made. The two runs' lines must be the same, the last frame's hash included, and so
# must their view, player, floor and card lines. It prints every line. When PACKAGE names no file, as before `./preburst
# import` has written one, it prints the line the test's SKIP_REGULAR_EXPRESSION matches and returns.
cmake_minimum_required(VERSION 3.25)

foreach(variable IN ITEMS NAME PREBURST_PORT PACKAGE SCRIPT TICKS FLOOR AREA)
    if("${${variable}}" STREQUAL "")
        message(FATAL_ERROR "preburst_floor: ${variable} is not set")
    endif()
endforeach()
if(NOT EXISTS "${PACKAGE}")
    message("${NAME}: skipped, no package at ${PACKAGE}: ./preburst import writes it")
    return()
endif()

include("${CMAKE_CURRENT_LIST_DIR}/run_port.cmake")
set(PREBURST_RUN_ARGS --start-floor "${FLOOR}" --models-report --check-models)
foreach(run IN ITEMS first second)
    preburst_run_headless(${NAME} "the ${run} run to ${FLOOR}" "${TICKS}" ${run} ${run}_card errors ${run}_output)
    foreach(kind IN ITEMS view player floor)
        string(REGEX MATCH "preburst_${kind}: [^\n]*" ${run}_${kind} "${${run}_output}")
        message("${${run}_${kind}}")
    endforeach()
    message("${${run}_card}")
    string(REGEX MATCHALL "preburst_models?[_a-z]*: [^\n]*" models "${${run}_output}")
    string(REPLACE ";" "\n" shown "${models}")
    message("${shown}")

    preburst_check_line(${NAME} "${${run}}" 1 10 5 6 14)
    string(REGEX MATCH "${PREBURST_LINE}" matched "${${run}}")
    if(NOT CMAKE_MATCH_8 MATCHES "(^| )14$")
        message(FATAL_ERROR "${NAME}: the run left the offline game, phase 14, before its end:\n${${run}}")
    endif()
    if(NOT "${${run}_floor}" MATCHES "^preburst_floor: ${FLOOR} area ${AREA} asked [0-9]+ arrived [0-9]+ tick [0-9]+$")
        message(FATAL_ERROR "${NAME}: the run did not stand on floor ${FLOOR}, area ${AREA}, at its end:\n"
                            "${${run}_floor}")
    endif()
    set(totals "preburst_models: files [0-9]+ found [0-9]+ misses [0-9]+ reads [0-9]+ reused [0-9]+ ")
    string(APPEND totals "released [0-9]+ failures ([0-9]+) unbinds [0-9]+")
    if(NOT "${${run}_output}" MATCHES "${totals}")
        message(FATAL_ERROR "${NAME}: the run gave no models' line:\n${${run}_output}")
    endif()
    if(NOT CMAKE_MATCH_1 EQUAL 0)
        message(FATAL_ERROR "${NAME}: the run failed to read ${CMAKE_MATCH_1} entries:\n${errors}")
    endif()
    if(NOT "${${run}_output}" MATCHES "preburst_models: load_us [0-9]+ hash_us [0-9]+ unbound ([0-9]+)")
        message(FATAL_ERROR "${NAME}: the run gave no unbound draws' line:\n${${run}_output}")
    endif()
    if(NOT CMAKE_MATCH_1 EQUAL 0)
        message(FATAL_ERROR "${NAME}: the run drew ${CMAKE_MATCH_1} times a model no load bound (the "
                            "preburst_models_unbound lines above)")
    endif()
    if(NOT "${${run}_output}" MATCHES "preburst_model_check: draws [1-9][0-9]* [^\n]* unreported ([0-9]+) ")
        message(FATAL_ERROR "${NAME}: the run checked no bound model's bytes:\n${${run}_output}")
    endif()
    if(NOT CMAKE_MATCH_1 EQUAL 0)
        message(FATAL_ERROR "${NAME}: the run changed a bound model's bytes ${CMAKE_MATCH_1} times without a seam's "
                            "report (the preburst_model_check_unreported lines above)")
    endif()
    foreach(write IN ITEMS "preburst_models: [^\n]* unresolved_writes ([0-9]+) "
                           "preburst_models: [^\n]* pair_unfollowed ([0-9]+) "
                           "preburst_chunk: calls [^\n]* unfollowed_writes ([0-9]+)")
        if(NOT "${${run}_output}" MATCHES "${write}")
            message(FATAL_ERROR "${NAME}: the run gave no line of ${write}:\n${${run}_output}")
        endif()
        if(NOT CMAKE_MATCH_1 EQUAL 0)
            message(FATAL_ERROR "${NAME}: ${CMAKE_MATCH_1} of the game's writes into its models a seam took draw "
                                "otherwise than the console's (${write}):\n${errors}")
        endif()
    endforeach()
    foreach(kit IN ITEMS "preburst_chunk: calls [0-9]+ failures ([0-9]+) " "preburst_ginja: [^\n]* failures ([0-9]+) "
                         "preburst_models: [^\n]* shape_failures ([0-9]+) "
                         "preburst_models: [^\n]* shape_motion_failures ([0-9]+) ")
        if(NOT "${${run}_output}" MATCHES "${kit}")
            message(FATAL_ERROR "${NAME}: the run gave no line of ${kit}:\n${${run}_output}")
        endif()
        if(NOT CMAKE_MATCH_1 EQUAL 0)
            message(FATAL_ERROR "${NAME}: ${CMAKE_MATCH_1} draws or blends failed in the Ninja kit (${kit}), as "
                                "when a model is bound past the renderer's capacities:\n${errors}")
        endif()
    endforeach()
endforeach()

foreach(kind IN ITEMS "" _view _player _floor _card)
    if(NOT "${first${kind}}" STREQUAL "${second${kind}}")
        message(FATAL_ERROR "${NAME}: the two runs differ, so the run is not deterministic:\n"
                            "${first${kind}}\n${second${kind}}")
    endif()
endforeach()
