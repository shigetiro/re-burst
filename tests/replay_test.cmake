# A recorded run runs again as it ran: preburst_port --headless from the package, with --record and then --replay
# (adapter/preburst_port.c), their recordings under OUT_DIR:
#   cmake -DNAME=<test> -DPREBURST_PORT=<preburst_port> -DPACKAGE=<preburst.pkg> -DOUT_DIR=<dir> -DBOOT=<boot_input.txt>
#         -DBOOT_TICKS=<n> -DSCRIPT=<episode1_input.txt> -DTICKS=<n> -DFLOOR=<episode>:<floor> -DPYTHON=<python>
#         -P replay_test.cmake
#
# A whole run: BOOT's presses for BOOT_TICKS, recorded, must exit 0; its replay, which takes no script and no --ticks,
# must exit 0 by itself where the recording ends, both with --check-models, which ends a run with exit 1 when a bound
# model's bytes changed without a seam's report, with the same line of the saves and of the card and no line of a
# recording cut short.
#
# A run that stops: SCRIPT's presses into Pioneer 2 and --start-floor FLOOR, a floor one of whose files the package
# leaves out, recorded: the run aborts at the file (tests/pending_test.cmake), which leaves the recording up to that
# tick. Its replay must abort too, and both crash reports must have the same line of sonarlib's DVD kit and the same
# lines of the run's tick, the main loop's phase and the floor, the first with "recording: <file>" and the second with
# "replay: <file>". These runs have no core dump where a POSIX shell can turn it off.
#
# A run that stopped where its replay does not: the whole run's recording, cut to its first half by PYTHON, must replay
# to its last tick, exit 0, and print the line of a recording cut short.
#
# It prints every line it checks. When PACKAGE names no file it prints the line the test's SKIP_REGULAR_EXPRESSION
# matches and returns.
cmake_minimum_required(VERSION 3.25)

foreach(variable IN ITEMS NAME PREBURST_PORT PACKAGE OUT_DIR BOOT BOOT_TICKS SCRIPT TICKS FLOOR PYTHON)
    if("${${variable}}" STREQUAL "")
        message(FATAL_ERROR "preburst_replay: ${variable} is not set")
    endif()
endforeach()
if(NOT EXISTS "${PACKAGE}")
    message("${NAME}: skipped, no package at ${PACKAGE}: ./preburst import writes it")
    return()
endif()
if(NOT CMAKE_HOST_WIN32)
    find_program(shell sh)
endif()
file(REMOVE_RECURSE "${OUT_DIR}")
file(MAKE_DIRECTORY "${OUT_DIR}")

# Runs preburst_port --headless with the arguments given, setting result, output, stderr and shown, stderr's last 6000
# bytes for a failure's message.
macro(run_port)
    set(command "${PREBURST_PORT}" --package "${PACKAGE}" --headless ${ARGN})
    if(shell)
        set(command "${shell}" -c "ulimit -c 0 && exec \"$@\"" sh ${command}) # no ';': it would end a list's item
    endif()
    execute_process(COMMAND ${command} RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE stderr TIMEOUT 900)
    set(shown "${stderr}")
    string(LENGTH "${shown}" length)
    if(length GREATER 6000)
        math(EXPR from "${length} - 6000")
        string(SUBSTRING "${shown}" ${from} -1 shown)
    endif()
endmacro()

# Sets <prefix>_<line> to the output's line of each kind, "" without one.
macro(end_lines prefix)
    foreach(kind IN ITEMS preburst preburst_saves preburst_card preburst_replay)
        string(REGEX MATCH "(^|\n)${kind}: [^\n]*" ${prefix}_${kind} "${output}")
        string(STRIP "${${prefix}_${kind}}" ${prefix}_${kind})
    endforeach()
endmacro()

# A whole run.
set(whole "${OUT_DIR}/whole.rec")
run_port(--ticks "${BOOT_TICKS}" --input-script "${BOOT}" --record "${whole}" --check-models)
end_lines(recorded)
message("${NAME}: recorded: exit ${result}\n${recorded_preburst}\n${recorded_preburst_saves}\n"
        "${recorded_preburst_card}")
if(NOT result EQUAL 0 OR recorded_preburst STREQUAL "" OR recorded_preburst_saves STREQUAL "" OR NOT EXISTS "${whole}")
    message(FATAL_ERROR "${NAME}: the recorded run did not end with its lines and a recording:\n${output}${shown}")
endif()
run_port(--replay "${whole}" --check-models)
end_lines(replayed)
message("${NAME}: replayed: exit ${result}\n${replayed_preburst}\n${replayed_preburst_saves}\n"
        "${replayed_preburst_card}")
if(NOT result EQUAL 0 OR replayed_preburst STREQUAL "" OR NOT replayed_preburst_replay STREQUAL ""
   OR NOT replayed_preburst_saves STREQUAL recorded_preburst_saves
   OR NOT replayed_preburst_card STREQUAL recorded_preburst_card)
    message(FATAL_ERROR "${NAME}: the replay did not end by itself with the recorded run's saves and card:\n"
                        "${output}${shown}")
endif()

# A run that stops.
set(stopped "${OUT_DIR}/stopped.rec")
set(kinds "DVD[A-Za-z]+\\(\\): '[^'\n]*' is not in the package" "\nrun: headless, ticks [0-9]+\n" "\nphase: [0-9]+\n"
          "\nfloor: [^\n]*\n")
foreach(run IN ITEMS recording replay)
    if(run STREQUAL "recording")
        run_port(--ticks "${TICKS}" --input-script "${SCRIPT}" --start-floor "${FLOOR}" --record "${stopped}")
    else()
        run_port(--replay "${stopped}")
    endif()
    set(${run}_lines "")
    foreach(kind IN LISTS kinds)
        string(REGEX MATCH "${kind}" found "${stderr}")
        string(STRIP "${found}" found)
        if(found STREQUAL "")
            message(FATAL_ERROR "${NAME}: the ${run}'s run to ${FLOOR} has no match for \"${kind}\":\n"
                                "${output}${shown}")
        endif()
        string(APPEND ${run}_lines "${found}\n")
    endforeach()
    string(FIND "${stderr}" "\n${run}: ${stopped}\n" named)
    message("${NAME}: ${run}: exit ${result}\n${${run}_lines}")
    if(result EQUAL 0 OR named EQUAL -1 OR NOT stderr MATCHES "sonarlib crash report\n")
        message(FATAL_ERROR "${NAME}: the ${run}'s run to ${FLOOR} did not stop with a crash report that has "
                            "\"${run}: ${stopped}\":\n${output}${shown}")
    endif()
endforeach()
if(NOT replay_lines STREQUAL recording_lines)
    message(FATAL_ERROR "${NAME}: the replay stopped elsewhere than the recorded run:\n${recording_lines}\n"
                        "${replay_lines}")
endif()

# A run that stopped where its replay does not.
set(cut "${OUT_DIR}/cut.rec")
file(SIZE "${whole}" size)
math(EXPR half "${size} / 2")
execute_process(COMMAND "${PYTHON}" -c "import sys; d = open(sys.argv[2], 'rb').read(int(sys.argv[1])); \
open(sys.argv[3], 'wb').write(d)" "${half}" "${whole}" "${cut}" RESULT_VARIABLE result)
if(NOT result EQUAL 0)
    message(FATAL_ERROR "${NAME}: ${PYTHON} could not cut ${whole} to ${half} bytes")
endif()
run_port(--replay "${cut}")
end_lines(cut)
message("${NAME}: cut to ${half} of ${size} bytes: exit ${result}\n${cut_preburst_replay}\n${cut_preburst}")
if(NOT result EQUAL 0 OR cut_preburst STREQUAL ""
   OR NOT cut_preburst_replay MATCHES "^preburst_replay: cut short after [0-9]+ ticks: ")
    message(FATAL_ERROR "${NAME}: the replay of a recording cut short did not come to its end and say so:\n"
                        "${output}${shown}")
endif()
