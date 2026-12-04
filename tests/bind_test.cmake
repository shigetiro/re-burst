# Runs preburst_port --headless from the package into Pioneer 2 and into Forest 1, with --models-report and
# --check-models, and checks that every model the game drew there was bound at its load to the models compiled from it
# (seam/models.cpp) and that no byte of a bound model changed without a seam's report (seam/model_check.cpp):
#   cmake -DPREBURST_PORT=<preburst_port> -DPACKAGE=<preburst.pkg> -DCITY_SCRIPT=<city_input.txt> -DCITY_TICKS=<n>
#         -DFOREST_SCRIPT=<forest_input.txt> -DFOREST_TICKS=<n> -P bind_test.cmake
# Each run is preburst_city's (run_port.cmake), with its script's presses: CITY_SCRIPT's to Pioneer 2 and its walk,
# FOREST_SCRIPT's to Ragol's teleporter and Forest 1. Each line must show the game's main loop entering phases 1, 10, 5,
# 6 and 14 in that order, the last 14, the offline game, and the draws as preburst_city's must, and its models' lines
# must show files relocated and found in the package, models bound, no entry that failed to read, and no draw of a model
# no load bound: unbound 0, and its check's line models checked at draws and no change unreported: unreported 0.
# Forest 1's run must have relocated more files than Pioneer 2's. It prints every line, the models' among them: the
# counts by relocator, the files of no entry (preburst_models_miss) and, when there are any, the models drawn unbound
# (preburst_models_unbound) and the models changed unreported (preburst_model_check_unreported). When PACKAGE names no
# file, as before `./preburst import` has written one, it prints the line the test's SKIP_REGULAR_EXPRESSION matches and
# returns.
cmake_minimum_required(VERSION 3.25)

foreach(variable IN ITEMS PREBURST_PORT PACKAGE CITY_SCRIPT CITY_TICKS FOREST_SCRIPT FOREST_TICKS)
    if("${${variable}}" STREQUAL "")
        message(FATAL_ERROR "preburst_bind_every_draw: ${variable} is not set")
    endif()
endforeach()
if(NOT EXISTS "${PACKAGE}")
    message("preburst_bind_every_draw: skipped, no package at ${PACKAGE}: ./preburst import writes it")
    return()
endif()

include("${CMAKE_CURRENT_LIST_DIR}/run_port.cmake")
set(PREBURST_RUN_ARGS --models-report --check-models)
foreach(place IN ITEMS city forest)
    string(TOUPPER "${place}" upper)
    set(SCRIPT "${${upper}_SCRIPT}")
    preburst_run_headless(preburst_bind_every_draw "the run to ${place}" "${${upper}_TICKS}" line card errors output)
    preburst_check_line(preburst_bind_every_draw "${line}" 1 10 5 6 14)
    string(REGEX MATCH "${PREBURST_LINE}" matched "${line}")
    if(NOT CMAKE_MATCH_8 MATCHES "(^| )14$")
        message(FATAL_ERROR "preburst_bind_every_draw: the run to ${place} left the offline game, phase 14, before its "
                            "end:\n${line}")
    endif()
    string(REGEX MATCHALL "preburst_model(s|_check)[_a-z]*: [^\n]*" models "${output}")
    string(REPLACE ";" "\n" shown "${models}")
    message("${shown}")
    set(totals "preburst_models: files ([0-9]+) found ([0-9]+) misses ([0-9]+) reads ([0-9]+) reused ([0-9]+) ")
    string(APPEND totals "released ([0-9]+) failures ([0-9]+) unbinds ([0-9]+)")
    if(NOT output MATCHES "${totals}")
        message(FATAL_ERROR "preburst_bind_every_draw: the run to ${place} gave no models' line:\n${output}")
    endif()
    set(${place}_files "${CMAKE_MATCH_1}")
    set(found "${CMAKE_MATCH_2}")
    set(failures "${CMAKE_MATCH_7}")
    if(NOT output MATCHES "preburst_models: held bindings ([0-9]+) ")
        message(FATAL_ERROR "preburst_bind_every_draw: the run to ${place} gave no bindings' line:\n${output}")
    endif()
    set(bindings "${CMAKE_MATCH_1}")
    if(NOT output MATCHES "preburst_models: load_us [0-9]+ hash_us [0-9]+ unbound ([0-9]+)")
        message(FATAL_ERROR "preburst_bind_every_draw: the run to ${place} gave no unbound draws' line:\n${output}")
    endif()
    set(unbound "${CMAKE_MATCH_1}")
    if(NOT output MATCHES "preburst_model_check: draws ([0-9]+) models ([0-9]+) [^\n]* unreported ([0-9]+) ")
        message(FATAL_ERROR "preburst_bind_every_draw: the run to ${place} gave no models' check line:\n${output}")
    endif()
    if(NOT CMAKE_MATCH_1 GREATER 0 OR NOT CMAKE_MATCH_2 GREATER 0 OR NOT CMAKE_MATCH_3 EQUAL 0)
        message(FATAL_ERROR "preburst_bind_every_draw: the run to ${place} checked ${CMAKE_MATCH_2} models at "
                            "${CMAKE_MATCH_1} draws, ${CMAKE_MATCH_3} changes no seam reported (the "
                            "preburst_model_check_unreported lines above)")
    endif()
    if(NOT found GREATER 0 OR NOT bindings GREATER 0)
        message(FATAL_ERROR "preburst_bind_every_draw: the run to ${place} found ${found} files' models and holds "
                            "${bindings} bindings at its end")
    endif()
    if(NOT failures EQUAL 0)
        message(FATAL_ERROR "preburst_bind_every_draw: the run to ${place} failed to read ${failures} entries:\n"
                            "${errors}")
    endif()
    if(NOT unbound EQUAL 0)
        message(FATAL_ERROR "preburst_bind_every_draw: the run to ${place} drew ${unbound} times a model no load "
                            "bound (the preburst_models_unbound lines above)")
    endif()
endforeach()
if(NOT forest_files GREATER city_files)
    message(FATAL_ERROR "preburst_bind_every_draw: the run to Forest 1 relocated ${forest_files} files, Pioneer 2's "
                        "${city_files}")
endif()
