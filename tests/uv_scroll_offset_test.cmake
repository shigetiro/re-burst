# Runs preburst_game_test's three checks of the UV scrolls' values against the bytes the console's own scrolls write,
# each in a process of its own: uv_scroll_offset_chunk (tests/game_chunk.cpp, scroll_chunk_plist_uvs),
# uv_scroll_offset_pair (tests/game_chunk.cpp, StripBufferPair) and uv_scroll_offset_ginja (tests/game_ginja.cpp,
# scroll_ginja_mesh_uvs and UvScrollBuffer). Each must pass.
#   cmake -DGAME_TEST=<preburst_game_test> -P uv_scroll_offset_test.cmake
cmake_minimum_required(VERSION 3.25)

if("${GAME_TEST}" STREQUAL "")
    message(FATAL_ERROR "preburst_uv_scroll_offset: GAME_TEST is not set")
endif()
set(failed "")
foreach(check IN ITEMS uv_scroll_offset_chunk uv_scroll_offset_pair uv_scroll_offset_ginja)
    execute_process(COMMAND "${GAME_TEST}" ${check} RESULT_VARIABLE code OUTPUT_VARIABLE output ERROR_VARIABLE errors)
    message("${output}${errors}")
    if(NOT code EQUAL 0 OR NOT output MATCHES "preburst_${check}: passed")
        list(APPEND failed "${check} (exit ${code})")
    endif()
endforeach()
if(NOT "${failed}" STREQUAL "")
    message(FATAL_ERROR "preburst_uv_scroll_offset: failed: ${failed}")
endif()
message("preburst_uv_scroll_offset: passed")
