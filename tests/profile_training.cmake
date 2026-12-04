# The profile-guided build's training (sonarlib's cmake/SonarProfile.cmake), as Animal Crossing's port trains:
#   cmake -DSTEP=prepare -DPREBURST_PORT=<preburst_port> -DPACKAGE=<preburst.pkg> -DSCRIPT=<forest_input.txt>
#         -DTICKS=<n> -DOUT_DIR=<dir> -P profile_training.cmake
#   cmake -DSTEP=play -DPREBURST_PORT=<preburst_port> -DPACKAGE=<preburst.pkg> -DOUT_DIR=<dir> -P profile_training.cmake
# The preparation, which runs before the training's reset, so its counts are dropped: SCRIPT's presses, the menus, the
# town's walk and Forest 1, recorded headless to TICKS. The play: that recording replayed in the player's window, in
# real time, a virtual one of 2560x1440 on the host's GPU with the limiter at 120 fps and the settings' defaults, its
# user directories under OUT_DIR. Both run on SDL's offscreen video and dummy audio drivers: nothing opens on the
# desktop, nothing plays and no player's file is read or written.
#
# The runs train, they check little: each must exit 0 with its run line. When PACKAGE names no file it prints the line
# the tests' SKIP_REGULAR_EXPRESSION matches and returns.
cmake_minimum_required(VERSION 3.25)

if(NOT EXISTS "${PACKAGE}")
    message("preburst_profile_training: skipped, no package at ${PACKAGE}: ./preburst import writes it")
    return()
endif()
set(variables PREBURST_PORT OUT_DIR)
if(STEP STREQUAL "prepare")
    list(APPEND variables SCRIPT TICKS)
elseif(NOT STEP STREQUAL "play")
    message(FATAL_ERROR "preburst_profile_training: STEP is not prepare or play")
endif()
foreach(variable IN LISTS variables)
    if("${${variable}}" STREQUAL "")
        message(FATAL_ERROR "preburst_profile_training: ${variable} is not set")
    endif()
endforeach()

set(recording "${OUT_DIR}/forest.rec")
if(STEP STREQUAL "prepare")
    file(REMOVE_RECURSE "${OUT_DIR}")
    file(MAKE_DIRECTORY "${OUT_DIR}")
    set(command "${PREBURST_PORT}" --package "${PACKAGE}" --headless --ticks "${TICKS}" --input-script "${SCRIPT}"
                --record "${recording}")
else()
    if(NOT EXISTS "${recording}")
        message(FATAL_ERROR "preburst_profile_training: the preparation's recording is missing from ${OUT_DIR}")
    endif()
    file(REMOVE_RECURSE "${OUT_DIR}/user")
    set(command "${PREBURST_PORT}" --package "${PACKAGE}" --replay "${recording}" --virtual --size 2560x1440
                --user-dir "${OUT_DIR}/user" --set sonar.video.pacing=limiter --set sonar.video.frame_limit=120)
endif()
execute_process(COMMAND "${CMAKE_COMMAND}" -E env SDL_VIDEO_DRIVER=offscreen SDL_AUDIO_DRIVER=dummy ${command}
                RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE errors)
string(REGEX MATCH "preburst: ticks [^\n]*" line "${output}")
if(NOT result EQUAL 0 OR line STREQUAL "")
    string(LENGTH "${errors}" length)
    if(length GREATER 4000)
        math(EXPR from "${length} - 4000")
        string(SUBSTRING "${errors}" ${from} -1 errors)
    endif()
    message(FATAL_ERROR "preburst_profile_training: the ${STEP} run failed (${result}):\n${output}${errors}")
endif()
message("${STEP}: ${line}")
