# A headless run of preburst_port, for the tests that check its lines (boot_test.cmake, maker_test.cmake,
# city_test.cmake and bind_test.cmake), which include this file after checking PREBURST_PORT, PACKAGE and SCRIPT.
#
# preburst_run_headless(<test> <run> <ticks> <line> <card> <errors> [<output>]) runs PREBURST_PORT --headless from
# PACKAGE to the limit <ticks>, on the null sinks, deterministic, with SCRIPT's device script (--input-script) as the
# player's presses and with --check-texels, which hashes every texture's texels again each time it is drawn, and with
# the arguments in the list PREBURST_RUN_ARGS after them when the caller sets it (--models-report's, say). The run
# must exit 0 with one run line and one card line (adapter/preburst_port.c), and allocate no record its pool's node
# does not hold, else the test fails, naming <test> and <run>. It prints the run line, and sets <line> to it, <card> to
# the card line, <errors> to the run's stderr and <output>, when given, to its whole stdout, for the lines that follow
# the run line.
#
# PREBURST_LINE is the run line's pattern. Its groups: 1 the ticks, 2 the frames, 3 the audio frames, 4 the loud ones, 5
# the draws, 6 the text draws, 7 the counts "dropped <n> refused <n> untextured <n> stale <n> unbound <n>" as one
# group, since CMake keeps nine, 8 the phases and 9 the hash.
string(CONCAT PREBURST_LINE "preburst: ticks ([0-9]+) frames ([0-9]+) audio ([0-9]+) loud ([0-9]+) draws ([0-9]+) "
                       "text ([0-9]+) (dropped [0-9]+ refused [0-9]+ untextured [0-9]+ stale [0-9]+ unbound [0-9]+) "
                       "phases ([-+0-9 ]+) hash ([0-9a-f]+)")

# preburst_fail(<text>...) fails the test with the texts, one after the other, as message(FATAL_ERROR) does. When the
# preburst-import built beside PREBURST_PORT is newer than PACKAGE, it says so after them: the package may hold what an
# older importer wrote, where this build reads, or a test's fixed presses expect, what the built one writes.
# `./preburst build` imports again by itself then; `./preburst test`, and a tree built by cmake alone, do not.
function(preburst_fail)
    set(text "")
    math(EXPR last "${ARGC} - 1")
    foreach(index RANGE ${last})
        string(APPEND text "${ARGV${index}}")
    endforeach()
    cmake_path(GET PREBURST_PORT PARENT_PATH tree)
    cmake_path(GET PREBURST_PORT EXTENSION suffix)
    set(importer "${tree}/preburst-import${suffix}")
    if(EXISTS "${importer}" AND EXISTS "${PACKAGE}" AND "${importer}" IS_NEWER_THAN "${PACKAGE}")
        string(APPEND text "\nThe package is older than the importer (${importer} is newer than ${PACKAGE}): "
                           "`./preburst import` writes it again. Run the test on that package before reading this "
                           "as the build's failure.")
    endif()
    message(FATAL_ERROR "${text}")
endfunction()

function(preburst_run_headless test run ticks line card errors)
    string(TIMESTAMP started "%s")
    execute_process(COMMAND "${PREBURST_PORT}" --package "${PACKAGE}" --headless --ticks "${ticks}"
                            --input-script "${SCRIPT}" --check-texels ${PREBURST_RUN_ARGS}
                    RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE stderr TIMEOUT 900)
    string(TIMESTAMP ended "%s")
    math(EXPR seconds "${ended} - ${started}")
    string(REGEX MATCHALL "preburst: [^\n]*" found "${output}")
    string(REGEX MATCHALL "preburst_card: [^\n]*" cards "${output}")
    list(LENGTH found count)
    list(LENGTH cards card_count)
    message("${run}: exit ${result}, ${seconds} s: ${found}")
    if(NOT result EQUAL 0 OR NOT count EQUAL 1 OR NOT found MATCHES "^${PREBURST_LINE}$" OR NOT card_count EQUAL 1)
        set(shown "${stderr}")
        string(LENGTH "${shown}" length)
        if(length GREATER 4000)
            math(EXPR from "${length} - 4000")
            string(SUBSTRING "${shown}" ${from} -1 shown)
        endif()
        preburst_fail("${test}: ${run} did not exit 0 with one line and one card line:\n${output}${shown}")
    endif()
    # Each record from the game's pools fits its node, the console's size scaled (seam/preburst_seam.h, The heap):
    # sonarlib logs one that does not as an error.
    string(REGEX MATCH "[^\n]*overruns its slot[^\n]*" overrun "${stderr}")
    if(overrun)
        preburst_fail("${test}: ${run} allocated a record its pool's node does not hold:\n${overrun}")
    endif()
    set(${line} "${found}" PARENT_SCOPE)
    set(${card} "${cards}" PARENT_SCOPE)
    set(${errors} "${stderr}" PARENT_SCOPE)
    if(ARGC GREATER 6)
        set(${ARGV6} "${output}" PARENT_SCOPE)
    endif()
endfunction()

# preburst_check_line(<test> <line> <phase>...) fails the test unless the run line <line> shows the game's main loop
# entering the phases given in that order, others perhaps between them, the game's sound mixing loud frames, and the
# screen's draws (seam/screen.c) reaching the Ninja kit with none dropped, refused by core, drawn untextured for want of
# a texture or drawn from stale texels. The draws of a model no load bound (unbound) it leaves to bind_test.cmake.
function(preburst_check_line test line)
    string(REGEX MATCH "${PREBURST_LINE}" matched "${line}")
    set(loud "${CMAKE_MATCH_4}")
    set(draws "${CMAKE_MATCH_5}")
    set(counts "${CMAKE_MATCH_7}")
    string(REPLACE " " ";" phases "${CMAKE_MATCH_8}")
    set(wanted ${ARGN})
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
        string(REPLACE ";" ", " all "${ARGN}")
        preburst_fail("${test}: the game did not enter phases ${all} in order; it waited for ${wanted}:\n${line}")
    endif()
    if(NOT loud GREATER 0)
        preburst_fail("${test}: the game's sound mixed no loud frame:\n${line}")
    endif()
    if(NOT draws GREATER 0)
        preburst_fail("${test}: no draw reached the Ninja kit:\n${line}")
    endif()
    if(NOT counts MATCHES "^dropped 0 refused 0 untextured 0 stale 0 unbound [0-9]+$")
        preburst_fail("${test}: the screen's draws were not all drawn as the game drew them, ${counts}:\n${line}")
    endif()
endfunction()

# preburst_check_stubs(<test> <run> <errors>) fails the test when the run's stderr <errors> shows a draw, texture or
# draw state call reaching GX's stubs, each of which logs its first call (seam/gx_stubs.c): the GX calls that the
# overrides hand to the seams (seam/screen.c, texture.c and chunk.cpp) and never to GX's stubs, the indirect lookups'
# with them (step 17j). GXSetProjection and
# GXSetViewport are left out: the overrides still set them in GX's state as well, which GXGetProjectionv and
# GXGetViewportv read back until step 17.
function(preburst_check_stubs test run errors)
    set(drawn GXBegin GXLoadTexObj GXInitTexObj GXInitTexObjCI GXInitTexObjLOD GXInitTlutObj GXLoadTlut GXSetBlendMode
              GXSetZMode GXSetZCompLoc GXSetAlphaCompare GXSetCullMode GXSetScissorBoxOffset GXLoadPosMtxImm
              GXSetCurrentMtx GXSetTevOp GXSetTevOrder GXSetNumTevStages GXSetLineWidth GXSetTevIndWarp GXSetTevDirect
              GXSetNumIndStages GXSetIndTexOrder GXSetIndTexCoordScale GXSetIndTexMtx)
    foreach(function IN LISTS drawn)
        if(errors MATCHES "preburst\\.gx: ${function} does nothing")
            preburst_fail("${test}: ${run} reached GX's stub ${function}, which the seams replace")
        endif()
    endforeach()
endfunction()
