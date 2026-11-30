# Runs preburst_game_test's strip_hash check twice (tests/game_strip.cpp): three frames of the game's 3D strips on the
# null sink. Each run must pass and print its last frame's hash, and the two hashes must be the same.
#   cmake -DGAME_TEST=<preburst_game_test> -P strip_hash_test.cmake
cmake_minimum_required(VERSION 3.25)

if("${GAME_TEST}" STREQUAL "")
    message(FATAL_ERROR "preburst_strip_hash: GAME_TEST is not set")
endif()
foreach(run IN ITEMS first second)
    execute_process(COMMAND "${GAME_TEST}" strip_hash RESULT_VARIABLE code OUTPUT_VARIABLE output ERROR_VARIABLE errors)
    if(NOT code EQUAL 0)
        message(FATAL_ERROR "preburst_strip_hash: the ${run} run failed, exit ${code}:\n${output}${errors}")
    endif()
    string(REGEX MATCH "preburst_strip_hash: [0-9a-f]+" ${run} "${output}")
    if("${${run}}" STREQUAL "")
        message(FATAL_ERROR "preburst_strip_hash: the ${run} run printed no hash:\n${output}")
    endif()
endforeach()
if(NOT "${first}" STREQUAL "${second}")
    message(FATAL_ERROR "preburst_strip_hash: the two runs differ, so the strips' frames are not deterministic:\n"
                        "${first}\n${second}")
endif()
message("${first}\npreburst_strip_hash: passed")
