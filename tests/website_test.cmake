# Runs preburst_port --headless from the package once, choosing WEBSITE at the title:
#   cmake -DPREBURST_PORT=<preburst_port> -DPACKAGE=<preburst.pkg> -DSCRIPT=<website_input.txt> -DTICKS=<n>
#         -P website_test.cmake
# WEBSITE enters the modem check's phase 19, which hands the console over to the disc's web browser, iwanaga.dol,
# through switcher.dol (pso/system/SwitcherLaunch.cpp), a program the port does not have: LaunchDol's seam starts it
# through the Dolphin SDK kit (override/LaunchDol.cpp, seam/boot.cpp), which names it in the log and boots the disc
# again, as the console did when the browser ended. A new process would play the same presses again and reset again,
# so sonarlib ends a run a device script drives at its reset. The run must exit 0 before the limit's tick, with no run
# line, the kit's line for the browser once, one reset, its end there, and no panic, where it stopped with one before.
#
# When PACKAGE names no file, as before `./preburst import` has written one, it prints the line the test's
# SKIP_REGULAR_EXPRESSION matches and returns.
cmake_minimum_required(VERSION 3.25)

foreach(variable IN ITEMS PREBURST_PORT PACKAGE SCRIPT TICKS)
    if("${${variable}}" STREQUAL "")
        message(FATAL_ERROR "preburst_website: ${variable} is not set")
    endif()
endforeach()
if(NOT EXISTS "${PACKAGE}")
    message("preburst_website: skipped, no package at ${PACKAGE}: ./preburst import writes it")
    return()
endif()

execute_process(COMMAND "${PREBURST_PORT}" --package "${PACKAGE}" --headless --ticks "${TICKS}"
                        --input-script "${SCRIPT}"
                RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE errors TIMEOUT 900)
string(REGEX MATCHALL "the game starts iwanaga\\.dol, a program of its disc" browsers "${errors}")
string(REGEX MATCHALL "the game starts " starts "${errors}")
string(REGEX MATCHALL "os: reset with code" resets "${errors}")
string(REGEX MATCHALL "the reset ends the program" ends "${errors}")
list(LENGTH browsers browser_count)
list(LENGTH starts start_count)
list(LENGTH resets reset_count)
list(LENGTH ends end_count)
message("preburst_website: exit ${result}, the browser ${browser_count} times, starts ${start_count}, "
        "resets ${reset_count}, ends ${end_count}")
set(shown "${errors}")
string(LENGTH "${shown}" length)
if(length GREATER 4000)
    math(EXPR from "${length} - 4000")
    string(SUBSTRING "${shown}" ${from} -1 shown)
endif()
if(NOT result EQUAL 0 OR NOT browser_count EQUAL 1 OR NOT start_count EQUAL 1 OR NOT reset_count EQUAL 1
   OR NOT end_count EQUAL 1 OR errors MATCHES "OSPanic")
    message(FATAL_ERROR "preburst_website: WEBSITE did not start the browser once and boot the disc again:\n${shown}")
endif()
if(output MATCHES "preburst: ticks ")
    message(FATAL_ERROR "preburst_website: the run reached the limit's tick, so WEBSITE did not reset:\n${output}")
endif()
