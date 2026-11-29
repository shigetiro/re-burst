# Runs preburst_port --headless --goldens from the package twice, with a script's presses:
#   cmake [-DNAME=<test>] -DPREBURST_PORT=<preburst_port> -DPACKAGE=<preburst.pkg> -DSCRIPT=<presses> -DTICKS=<n>
#         -DSCENES=<scenes> -DOUT_DIR=<dir> -DLAVAPIPE_ICD=<lavapipe's ICD> -P goldens_test.cmake
# NAME, preburst_goldens by default, starts each line it prints. Each run is preburst_boot's, with SCRIPT's presses, but
# on the GPU sink with no window, through SDL's offscreen video driver and lavapipe's Vulkan, with SDL's dummy audio
# driver, so nothing opens on the desktop: it writes the frames SCENES names into OUT_DIR/run1, then OUT_DIR/run2
# (sonar/dev/goldens.h). Each must exit 0 with the line "preburst_port: goldens scenes <S>", S the scenes SCENES names,
# and each scene's picture must be the same in both runs, byte for byte, and must not be one color, the frame's clear
# alone, as each scene holds the game's text or pictures.
#
# With -DDISPLAY=<width>x<height> -DREFERENCE=<dir> -DSL_CAPTURE=<sl-capture> it runs once, at a display of that size,
# 480 high and 640 wide or wider (--display), and each scene's picture, the game's 640 in its middle, must be
# REFERENCE's, a run at the console's size, within sl-capture compare's threshold on every pixel, and the columns added
# beside it one color, the frame's clear. The threshold, -DTHRESHOLD, is 8 by default: core maps the game's columns
# onto a wider frame in floats, which moves an edge's coverage by a few levels, so the middle is not the same byte for
# byte. At a THRESHOLD of 0 each picture must be REFERENCE's byte for byte. -DSETTINGS=<key>=<value>[;...] are the
# run's --set overrides. -DREGIONS=<name>,<x>,<y>,<w>,<h>,<anchor>[;...], rectangles of the game's picture each anchored
# left, center or right as the game's draws there are, compares only those, each at its anchor's place in the wider
# frame (sl-capture compare --region), not the middle and the sides. A THRESHOLD of "changed", for a setting that changes the picture, runs twice, and the two runs
# must be the same byte for byte while at least one scene's picture differs from REFERENCE's: the setting reached the
# draws. It prints each scene's largest difference.
#
# It prints every line it checks. When PACKAGE names no file or there is no lavapipe it prints the line the test's
# SKIP_REGULAR_EXPRESSION matches and returns.
cmake_minimum_required(VERSION 3.25)

if("${NAME}" STREQUAL "")
    set(NAME preburst_goldens)
endif()
foreach(variable IN ITEMS PREBURST_PORT PACKAGE SCRIPT TICKS SCENES OUT_DIR)
    if("${${variable}}" STREQUAL "")
        message(FATAL_ERROR "${NAME}: ${variable} is not set")
    endif()
endforeach()
if(NOT EXISTS "${PACKAGE}")
    message("${NAME}: skipped, no package at ${PACKAGE}: ./preburst import writes it")
    return()
endif()
if("${LAVAPIPE_ICD}" STREQUAL "")
    message("${NAME}: skipped, no lavapipe ICD for the offscreen driver's Vulkan")
    return()
endif()

# The scenes: each line's first word, less comments and blank lines.
file(STRINGS "${SCENES}" lines REGEX "^[^# ]")
set(scenes "")
foreach(line IN LISTS lines)
    string(REGEX MATCH "^[^ ]+" scene "${line}")
    list(APPEND scenes "${scene}")
endforeach()
list(LENGTH scenes wanted)

set(width 640)
set(runs 1 2)
set(display "")
if(NOT "${DISPLAY}" STREQUAL "")
    foreach(variable IN ITEMS REFERENCE SL_CAPTURE)
        if("${${variable}}" STREQUAL "")
            message(FATAL_ERROR "${NAME}: DISPLAY needs ${variable}")
        endif()
    endforeach()
    if(NOT DISPLAY MATCHES "^([0-9]+)x480$" OR CMAKE_MATCH_1 LESS 640)
        message(FATAL_ERROR "${NAME}: DISPLAY ${DISPLAY} is not 640 wide or wider and 480 high")
    endif()
    set(width ${CMAKE_MATCH_1})
    set(runs 1)
    if(THRESHOLD STREQUAL "changed")
        set(runs 1 2)
    endif()
    set(display --display "${DISPLAY}")
    foreach(setting IN LISTS SETTINGS)
        list(APPEND display --set "${setting}")
    endforeach()
    if("${THRESHOLD}" STREQUAL "")
        set(THRESHOLD 8)
    endif()
elseif(NOT "${SETTINGS}${REGIONS}" STREQUAL "")
    message(FATAL_ERROR "${NAME}: SETTINGS and REGIONS need DISPLAY")
endif()

foreach(run IN LISTS runs)
    set(dir "${OUT_DIR}/run${run}")
    file(REMOVE_RECURSE "${dir}")
    file(MAKE_DIRECTORY "${dir}")
    string(TIMESTAMP started "%s")
    execute_process(COMMAND "${CMAKE_COMMAND}" -E env SDL_VIDEO_DRIVER=offscreen SDL_AUDIO_DRIVER=dummy
                            "VK_DRIVER_FILES=${LAVAPIPE_ICD}" "${PREBURST_PORT}" --package "${PACKAGE}" --headless
                            --ticks "${TICKS}" --input-script "${SCRIPT}" --goldens "${SCENES}" "${dir}" ${display}
                    RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE errors TIMEOUT 900)
    string(TIMESTAMP ended "%s")
    math(EXPR seconds "${ended} - ${started}")
    string(LENGTH "${errors}" length)
    if(length GREATER 4000)
        math(EXPR from "${length} - 4000")
        string(SUBSTRING "${errors}" ${from} -1 errors)
    endif()
    string(REGEX MATCH "preburst_port: goldens scenes [0-9]+" line "${output}")
    message("run ${run}: exit ${result}, ${seconds} s: ${line}")
    if(NOT result EQUAL 0 OR NOT line STREQUAL "preburst_port: goldens scenes ${wanted}")
        message(FATAL_ERROR "${NAME}: run ${run} did not exit 0 with all ${wanted} scenes:\n${output}${errors}")
    endif()
endforeach()

# Each picture: a P6 PPM <width> x 480, its header "P6\n<width> 480\n255\n", the same in each run and not its first
# pixel's color throughout.
string(HEX "P6\n${width} 480\n255\n" header_wanted)
string(LENGTH "${header_wanted}" header_digits)
math(EXPR header_bytes "${header_digits} / 2")
math(EXPR pixel_count "${width} * 480")
foreach(scene IN LISTS scenes)
    set(pictures "")
    foreach(run IN LISTS runs)
        set(picture "${OUT_DIR}/run${run}/${scene}.ppm")
        if(NOT EXISTS "${picture}")
            message(FATAL_ERROR "${NAME}: no picture at ${picture}")
        endif()
        list(APPEND pictures "${picture}")
    endforeach()
    list(GET pictures 0 first)
    file(SHA256 "${first}" hash1)
    foreach(picture IN LISTS pictures)
        file(SHA256 "${picture}" hash)
        if(NOT hash STREQUAL hash1)
            message(FATAL_ERROR "${NAME}: ${scene}'s pictures differ between the runs:\n${first}\n${picture}")
        endif()
    endforeach()
    file(READ "${first}" header LIMIT ${header_bytes} HEX)
    if(NOT header STREQUAL header_wanted)
        message(FATAL_ERROR "${NAME}: ${scene}'s picture is not a ${width} x 480 P6 PPM: ${first}")
    endif()
    file(READ "${first}" pixels OFFSET ${header_bytes} HEX)
    string(SUBSTRING "${pixels}" 0 6 pixel)
    string(REPEAT "${pixel}" ${pixel_count} cleared)
    if(pixels STREQUAL cleared)
        message(FATAL_ERROR "${NAME}: ${scene}'s picture is one color, ${pixel}, the clear alone: ${first}")
    endif()
    message("${scene}: ${hash1}")
endforeach()

# The wider display's pictures against the console's size's: the middle within the threshold, the sides one color.
if(NOT "${DISPLAY}" STREQUAL "")
    if(NOT EXISTS "${SL_CAPTURE}")
        message(FATAL_ERROR "${NAME}: ${SL_CAPTURE} is not built")
    endif()
    math(EXPR added "${width} - 640")
    if(THRESHOLD STREQUAL "changed")
        if(NOT added EQUAL 0)
            message(FATAL_ERROR "${NAME}: a THRESHOLD of changed needs a display 640 wide")
        endif()
        set(changed 0)
        foreach(scene IN LISTS scenes)
            file(SHA256 "${OUT_DIR}/run1/${scene}.ppm" hash)
            file(SHA256 "${REFERENCE}/${scene}.ppm" reference)
            if(hash STREQUAL reference)
                message("${scene}: ${REFERENCE}'s byte for byte")
            else()
                math(EXPR changed "${changed} + 1")
                message("${scene}: differs from ${REFERENCE}'s")
            endif()
        endforeach()
        # Each scene's largest difference, at a threshold every pixel meets.
        execute_process(COMMAND "${SL_CAPTURE}" compare --port-reference "${REFERENCE}" --port "${OUT_DIR}/run1"
                                --scenes "${SCENES}" --threshold 255 --share 0
                        OUTPUT_VARIABLE output ERROR_VARIABLE errors)
        message("${output}${errors}")
        if(changed EQUAL 0)
            message(FATAL_ERROR "${NAME}: every picture is ${REFERENCE}'s byte for byte: ${SETTINGS} changed nothing")
        endif()
        message("${NAME}: ${changed} of ${wanted} pictures differ from ${REFERENCE}'s, the same in both runs")
    elseif(THRESHOLD EQUAL 0 AND added EQUAL 0)
        foreach(scene IN LISTS scenes)
            file(SHA256 "${OUT_DIR}/run1/${scene}.ppm" hash)
            file(SHA256 "${REFERENCE}/${scene}.ppm" reference)
            if(NOT hash STREQUAL reference)
                message(FATAL_ERROR "${NAME}: ${scene}'s picture is not ${REFERENCE}'s byte for byte")
            endif()
        endforeach()
        message("${NAME}: every picture is ${REFERENCE}'s byte for byte")
    else()
        set(sides "")
        if(NOT "${REGIONS}" STREQUAL "")
            set(sides --added ${added})
            foreach(region IN LISTS REGIONS)
                list(APPEND sides --region "${region}")
            endforeach()
        elseif(added GREATER 0)
            set(sides --added ${added} --uniform-sides)
        endif()
        execute_process(COMMAND "${SL_CAPTURE}" compare --port-reference "${REFERENCE}" --port "${OUT_DIR}/run1"
                                --scenes "${SCENES}" ${sides} --threshold ${THRESHOLD} --share 0
                        RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE errors)
        message("${output}${errors}")
        if(NOT result EQUAL 0)
            if("${REGIONS}" STREQUAL "")
                message(FATAL_ERROR "${NAME}: the pictures at ${DISPLAY} are not ${REFERENCE}'s in their middle within "
                                    "${THRESHOLD}, with sides of one color")
            endif()
            message(FATAL_ERROR "${NAME}: the regions at ${DISPLAY} are not ${REFERENCE}'s at their anchors' places "
                                "within ${THRESHOLD}")
        endif()
    endif()
endif()
