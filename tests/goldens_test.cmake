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

foreach(run IN ITEMS 1 2)
    set(dir "${OUT_DIR}/run${run}")
    file(REMOVE_RECURSE "${dir}")
    file(MAKE_DIRECTORY "${dir}")
    string(TIMESTAMP started "%s")
    execute_process(COMMAND "${CMAKE_COMMAND}" -E env SDL_VIDEO_DRIVER=offscreen SDL_AUDIO_DRIVER=dummy
                            "VK_DRIVER_FILES=${LAVAPIPE_ICD}" "${PREBURST_PORT}" --package "${PACKAGE}" --headless
                            --ticks "${TICKS}" --input-script "${SCRIPT}" --goldens "${SCENES}" "${dir}"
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

# Each picture: a P6 640 x 480 PPM, whose 15-byte header is "P6\n640 480\n255\n", the same in both runs and not its
# first pixel's color throughout.
foreach(scene IN LISTS scenes)
    set(first "${OUT_DIR}/run1/${scene}.ppm")
    set(second "${OUT_DIR}/run2/${scene}.ppm")
    foreach(picture IN ITEMS "${first}" "${second}")
        if(NOT EXISTS "${picture}")
            message(FATAL_ERROR "${NAME}: no picture at ${picture}")
        endif()
    endforeach()
    file(SHA256 "${first}" hash1)
    file(SHA256 "${second}" hash2)
    if(NOT hash1 STREQUAL hash2)
        message(FATAL_ERROR "${NAME}: ${scene}'s pictures differ between the runs:\n${first}\n${second}")
    endif()
    file(READ "${first}" header LIMIT 15 HEX)
    if(NOT header STREQUAL "50360a363430203438300a3235350a")
        message(FATAL_ERROR "${NAME}: ${scene}'s picture is not a 640 x 480 P6 PPM: ${first}")
    endif()
    file(READ "${first}" pixels OFFSET 15 HEX)
    string(SUBSTRING "${pixels}" 0 6 pixel)
    string(REPEAT "${pixel}" 307200 cleared)
    if(pixels STREQUAL cleared)
        message(FATAL_ERROR "${NAME}: ${scene}'s picture is one color, ${pixel}, the clear alone: ${first}")
    endif()
    message("${scene}: ${hash1}")
endforeach()
