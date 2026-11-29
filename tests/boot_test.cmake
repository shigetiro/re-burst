# Runs preburst_port --headless from the package twice, past the title:
#   cmake -DPREBURST_PORT=<preburst_port> -DPACKAGE=<preburst.pkg> -DSCRIPT=<boot_input.txt> -DTICKS=<n>
#         -P boot_test.cmake
# Each run is the game's boot to the limit's tick (run_port.cmake), with SCRIPT's presses, which the agreement and the
# time set's first message wait for. Each line must show the game's main loop entering phases 1, 10, 3 and 1 in that
# order (the logos; the boot's scenes, the agreement, the time set and the title; the opening movie once the title has
# waited; and the logos again, where the opening movie goes when it ends: init_movie_phase,
# ui/frontend/OpeningMovie.cpp; others may come between them), and the game's sound must have mixed loud frames. The
# screen's draws (seam/screen.c) must have reached the Ninja kit, with none dropped, refused by core, drawn untextured
# for want of a texture or drawn from stale texels; and no draw, texture or draw state call of the title's may have
# reached GX's stubs, each of which logs its first call (seam/gx_stubs.c). The two runs' lines must be the same, the
# last frame's hash included, as the boot is deterministic, and so must their card lines, the card the time set
# formatted in memory.
#
# It prints both lines. When PACKAGE names no file, as before `./preburst import` has written one, it prints the line
# the test's SKIP_REGULAR_EXPRESSION matches and returns.
cmake_minimum_required(VERSION 3.25)

foreach(variable IN ITEMS PREBURST_PORT PACKAGE SCRIPT TICKS)
    if("${${variable}}" STREQUAL "")
        message(FATAL_ERROR "preburst_boot: ${variable} is not set")
    endif()
endforeach()
if(NOT EXISTS "${PACKAGE}")
    message("preburst_boot: skipped, no package at ${PACKAGE}: ./preburst import writes it")
    return()
endif()

include("${CMAKE_CURRENT_LIST_DIR}/run_port.cmake")
# The GX calls the title's draws, textures and draw state make, which the overrides hand to the seams (seam/screen.c and
# texture.c) and never to GX's stubs. GXSetProjection and GXSetViewport are left out: the overrides still set them in
# GX's state as well, which GXGetProjectionv and GXGetViewportv read back until step 17.
set(drawn GXBegin GXLoadTexObj GXInitTexObj GXInitTexObjCI GXInitTexObjLOD GXInitTlutObj GXLoadTlut GXSetBlendMode
          GXSetZMode GXSetZCompLoc GXSetAlphaCompare GXSetCullMode GXSetScissorBoxOffset GXLoadPosMtxImm
          GXSetCurrentMtx GXSetTevOp GXSetTevOrder GXSetNumTevStages GXSetLineWidth)
set(lines "")
set(cards "")
foreach(run IN ITEMS 1 2)
    preburst_run_headless(preburst_boot "run ${run}" "${TICKS}" found card errors)
    foreach(function IN LISTS drawn)
        if(errors MATCHES "preburst\\.gx: ${function} does nothing")
            message(FATAL_ERROR "preburst_boot: run ${run} reached GX's stub ${function}, which the seams replace")
        endif()
    endforeach()
    list(APPEND lines "${found}")
    list(APPEND cards "${card}")
endforeach()

preburst_check_line(preburst_boot "${found}" 1 10 3 1)

list(GET lines 0 first)
list(GET lines 1 second)
if(NOT first STREQUAL second)
    message(FATAL_ERROR
            "preburst_boot: the two runs' lines differ, so the boot is not deterministic:\n${first}\n${second}")
endif()
list(GET cards 0 first)
list(GET cards 1 second)
if(NOT first STREQUAL second)
    message(FATAL_ERROR
            "preburst_boot: the two runs' cards differ, so the boot is not deterministic:\n${first}\n${second}")
endif()
