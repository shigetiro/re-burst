# Runs osp_port --headless from the package twice, past the title:
#   cmake -DOSP_PORT=<osp_port> -DPACKAGE=<osp.pkg> -DSCRIPT=<boot_input.txt> -DTICKS=<n> -P boot_test.cmake
# Each run is the game's boot on the null sinks, deterministic, ended at the limit's tick, with SCRIPT's device script
# (--input-script) as the player's presses, which the agreement and the time set's first message wait for, and with
# --check-texels, which hashes every texture's texels again each time it is drawn. Each must exit 0 with one line, the
# line must show the game's main loop entering phases 1, 10, 3 and 1 in that order (the logos; the boot's scenes, the
# agreement, the time set and the title; the opening movie once the title has waited; and the logos again, where the
# opening movie goes when it ends: init_movie_phase, ui/frontend/OpeningMovie.cpp; others may come between them), and
# the game's sound must have mixed loud frames. The screen's draws (seam/screen.c) must have reached the Ninja kit,
# with none dropped, refused by core, drawn untextured for want of a texture or drawn from stale texels; and no draw,
# texture or draw state call of the title's may have reached GX's stubs, each of which logs its first call
# (seam/gx_stubs.c). The two lines must be the same, the last frame's hash included, as the boot is deterministic.
#
# It prints both lines. When PACKAGE names no file, as before `./osp import` has written one, it prints the line the
# test's SKIP_REGULAR_EXPRESSION matches and returns.
cmake_minimum_required(VERSION 3.25)

foreach(variable IN ITEMS OSP_PORT PACKAGE SCRIPT TICKS)
    if("${${variable}}" STREQUAL "")
        message(FATAL_ERROR "osp_boot: ${variable} is not set")
    endif()
endforeach()
if(NOT EXISTS "${PACKAGE}")
    message("osp_boot: skipped, no package at ${PACKAGE}: ./osp import writes it")
    return()
endif()

# The counts after the draws are one group, as CMake keeps nine.
string(CONCAT pattern "osp: ticks ([0-9]+) frames ([0-9]+) audio ([0-9]+) loud ([0-9]+) draws ([0-9]+) "
                     "(dropped [0-9]+ refused [0-9]+ untextured [0-9]+ stale [0-9]+) phases ([-+0-9 ]+) "
                     "hash ([0-9a-f]+)")
# The GX calls the title's draws, textures and draw state make, which the overrides hand to the seams (seam/screen.c and
# texture.c) and never to GX's stubs. GXSetProjection and GXSetViewport are left out: the overrides still set them in
# GX's state as well, which GXGetProjectionv and GXGetViewportv read back until step 17.
set(drawn GXBegin GXLoadTexObj GXInitTexObj GXInitTexObjCI GXInitTexObjLOD GXInitTlutObj GXLoadTlut GXSetBlendMode
          GXSetZMode GXSetZCompLoc GXSetAlphaCompare GXSetCullMode GXSetScissorBoxOffset GXLoadPosMtxImm
          GXSetCurrentMtx GXSetTevOp GXSetTevOrder GXSetNumTevStages GXSetLineWidth)
set(lines "")
foreach(run IN ITEMS 1 2)
    string(TIMESTAMP started "%s")
    execute_process(COMMAND "${OSP_PORT}" --package "${PACKAGE}" --headless --ticks "${TICKS}"
                            --input-script "${SCRIPT}" --check-texels
                    RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE errors TIMEOUT 900)
    string(TIMESTAMP ended "%s")
    math(EXPR seconds "${ended} - ${started}")
    string(REGEX MATCHALL "osp: [^\n]*" found "${output}")
    list(LENGTH found count)
    message("run ${run}: exit ${result}, ${seconds} s: ${found}")
    foreach(function IN LISTS drawn)
        if(errors MATCHES "osp\\.gx: ${function} does nothing")
            message(FATAL_ERROR "osp_boot: run ${run} reached GX's stub ${function}, which the seams replace")
        endif()
    endforeach()
    string(LENGTH "${errors}" length)
    if(length GREATER 4000)
        math(EXPR from "${length} - 4000")
        string(SUBSTRING "${errors}" ${from} -1 errors)
    endif()
    if(NOT result EQUAL 0 OR NOT count EQUAL 1 OR NOT found MATCHES "^${pattern}$")
        message(FATAL_ERROR "osp_boot: run ${run} did not exit 0 with one line:\n${output}${errors}")
    endif()
    list(APPEND lines "${found}")
endforeach()

# The phases, in order: 1, 10, 3 and 1 each after the last.
string(REGEX MATCH "${pattern}" line "${found}")
set(loud "${CMAKE_MATCH_4}")
set(draws "${CMAKE_MATCH_5}")
set(counts "${CMAKE_MATCH_6}")
string(REPLACE " " ";" phases "${CMAKE_MATCH_7}")
set(wanted 1 10 3 1)
foreach(phase IN LISTS phases)
    list(LENGTH wanted left)
    if(left GREATER 0)
        list(GET wanted 0 next)
        if(phase STREQUAL next)
            list(REMOVE_AT wanted 0)
        endif()
    endif()
endforeach()
if(NOT wanted STREQUAL "")
    message(FATAL_ERROR "osp_boot: the game did not enter phases 1, 10, 3 and 1 in order; it waited for ${wanted}:\n"
                        "${line}")
endif()
if(NOT loud GREATER 0)
    message(FATAL_ERROR "osp_boot: the game's sound mixed no loud frame:\n${line}")
endif()
if(NOT draws GREATER 0)
    message(FATAL_ERROR "osp_boot: no draw reached the Ninja kit:\n${line}")
endif()
if(NOT counts STREQUAL "dropped 0 refused 0 untextured 0 stale 0")
    message(FATAL_ERROR "osp_boot: the screen's draws were not all drawn as the game drew them, ${counts}:\n${line}")
endif()

list(GET lines 0 first)
list(GET lines 1 second)
if(NOT first STREQUAL second)
    message(FATAL_ERROR "osp_boot: the two runs' lines differ, so the boot is not deterministic:\n${first}\n${second}")
endif()
