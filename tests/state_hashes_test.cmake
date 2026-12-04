# The state hashes along a run (adapter/preburst_port.c, --state-hashes; AC's state_test.cmake):
#   cmake -DPREBURST_PORT=<preburst_port> -DPACKAGE=<preburst.pkg> -DSCRIPT=<city_input.txt> -DTICKS=<n>
#         -DOUT_DIR=<dir> -P state_hashes_test.cmake
# preburst_port --headless to TICKS with SCRIPT's presses, recorded (--record), then the recording replayed (--replay),
# then a second run of SCRIPT's presses, not recorded, each writing --state-hashes: a line "<tick> <hash>" at each tick
# boundary, the game's pools, rand's state and the draw state. Each run must exit 0 with one run line and write a line
# for every tick from 0, a hash of 16 hex digits. The recorded run ends its recording as the next tick begins, so it
# and its replay hash TICKS ticks and the second run one fewer (adapter/preburst_port.c, watch_run). The replay's file
# must be the recorded run's byte for byte, and its run line the same but for the ticks and the audio, as it runs a
# tick past the recording's end; the second run's file must begin the recorded run's, as AC's runs of other kinds do.
# All with the host's address randomization on: the hashes leave the host's pointers and its stack guard out
# (seam/distance.cpp, hash_pools), and the game's own uses of an address, the items' amounts kept xor their own address
# (TItemObject::set_amount), read the console's addresses from main memory placed at them (sonarlib's dolphin_os kit).
# When there is no package it prints the line the test's SKIP_REGULAR_EXPRESSION matches and returns.
cmake_minimum_required(VERSION 3.25)

if(NOT EXISTS "${PACKAGE}")
    message("preburst_state_hashes: skipped, no package at ${PACKAGE}")
    return()
endif()
foreach(variable IN ITEMS PREBURST_PORT SCRIPT TICKS OUT_DIR)
    if("${${variable}}" STREQUAL "")
        message(FATAL_ERROR "preburst_state_hashes: ${variable} is not set")
    endif()
endforeach()
include("${CMAKE_CURRENT_LIST_DIR}/run_port.cmake")
file(REMOVE_RECURSE "${OUT_DIR}")
file(MAKE_DIRECTORY "${OUT_DIR}")
if(NOT CMAKE_HOST_WIN32)
    find_program(shell sh)
endif()

# run(<name> <line> <args>...): preburst_port --headless from PACKAGE with the args, no core dump where a POSIX shell
# can turn it off; it must exit 0 with one run line, which it prints and sets <line> to.
function(run name line)
    set(command "${PREBURST_PORT}" --package "${PACKAGE}" --headless ${ARGN})
    if(shell)
        set(command "${shell}" -c "ulimit -c 0 && exec \"$@\"" sh ${command}) # no ';': it would end a list's item
    endif()
    string(TIMESTAMP started "%s")
    execute_process(COMMAND ${command} RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE stderr TIMEOUT 900)
    string(TIMESTAMP ended "%s")
    math(EXPR seconds "${ended} - ${started}")
    string(REGEX MATCHALL "preburst: [^\n]*" found "${output}")
    list(LENGTH found count)
    message("preburst_state_hashes: ${name}: exit ${result}, ${seconds} s: ${found}")
    if(NOT result EQUAL 0 OR NOT count EQUAL 1 OR NOT found MATCHES "^${PREBURST_LINE}$")
        string(LENGTH "${stderr}" length)
        if(length GREATER 4000)
            math(EXPR from "${length} - 4000")
            string(SUBSTRING "${stderr}" ${from} -1 stderr)
        endif()
        preburst_fail("preburst_state_hashes: ${name} did not exit 0 with one run line:\n${output}${stderr}")
    endif()
    set(${line} "${found}" PARENT_SCOPE)
endfunction()

# read_hashes(<name> <file> <ticks> <out>): the file's text, which must be a line "<tick> <hash>" for each tick from 0,
# the hash 16 hex digits, and no fewer lines than <ticks>.
function(read_hashes name file ticks out)
    if(NOT EXISTS "${file}")
        preburst_fail("preburst_state_hashes: ${name} wrote no state hashes")
    endif()
    file(STRINGS "${file}" hash_lines)
    string(REPEAT "[0-9a-f]" 16 hex)
    set(expected 0)
    foreach(hash_line IN LISTS hash_lines)
        if(NOT hash_line MATCHES "^([0-9]+) ${hex}$" OR NOT CMAKE_MATCH_1 STREQUAL expected)
            preburst_fail("preburst_state_hashes: ${name}'s state hashes have no line for tick ${expected}:\n"
                          "${hash_line}")
        endif()
        math(EXPR expected "${expected} + 1")
    endforeach()
    if(expected LESS ticks)
        preburst_fail("preburst_state_hashes: ${name} hashed ${expected} ticks, fewer than ${ticks}")
    endif()
    message("preburst_state_hashes: ${name}: ${expected} ticks hashed")
    file(READ "${file}" text)
    set(${out} "${text}" PARENT_SCOPE)
endfunction()

set(recording "${OUT_DIR}/run.rec")
run("recorded run" recorded_line --ticks "${TICKS}" --input-script "${SCRIPT}" --record "${recording}"
    --state-hashes "${OUT_DIR}/recorded.txt")
read_hashes("the recorded run" "${OUT_DIR}/recorded.txt" ${TICKS} recorded)
run("replay" replayed_line --replay "${recording}" --state-hashes "${OUT_DIR}/replayed.txt")
read_hashes("the replay" "${OUT_DIR}/replayed.txt" ${TICKS} replayed)
math(EXPR fewer "${TICKS} - 1")
run("second run" second_line --ticks "${TICKS}" --input-script "${SCRIPT}" --state-hashes "${OUT_DIR}/second.txt")
read_hashes("the second run" "${OUT_DIR}/second.txt" ${fewer} second)

# first_difference(<a> <b> <other>): fails with the first tick where the lines of <a>'s and <b>'s files differ.
function(first_difference a b other)
    file(STRINGS "${a}" lines_a)
    file(STRINGS "${b}" lines_b)
    list(LENGTH lines_a count_a)
    list(LENGTH lines_b count_b)
    set(count ${count_a})
    if(count_b LESS count)
        set(count ${count_b})
    endif()
    math(EXPR last "${count} - 1")
    foreach(index RANGE ${last})
        list(GET lines_a ${index} line_a)
        list(GET lines_b ${index} line_b)
        if(NOT line_a STREQUAL line_b)
            preburst_fail("preburst_state_hashes: the ${other}'s state hashes part from the recorded run's at tick "
                          "${index}:\n${line_a}\n${line_b}")
        endif()
    endforeach()
    preburst_fail("preburst_state_hashes: the ${other}'s state hashes differ from the recorded run's")
endfunction()

if(NOT replayed STREQUAL recorded)
    first_difference("${OUT_DIR}/recorded.txt" "${OUT_DIR}/replayed.txt" "replay")
endif()
string(LENGTH "${second}" length)
string(SUBSTRING "${recorded}" 0 ${length} begun)
if(NOT second STREQUAL begun)
    first_difference("${OUT_DIR}/recorded.txt" "${OUT_DIR}/second.txt" "second run")
endif()
string(REGEX REPLACE " ticks [0-9]+| audio [0-9]+ loud [0-9]+" "" recorded_drawn "${recorded_line}")
string(REGEX REPLACE " ticks [0-9]+| audio [0-9]+ loud [0-9]+" "" replayed_drawn "${replayed_line}")
if(NOT replayed_drawn STREQUAL recorded_drawn)
    preburst_fail("preburst_state_hashes: the replay's run line differs from the recorded run's in more than its "
                  "ticks and audio:\n${recorded_line}\n${replayed_line}")
endif()
message("preburst_state_hashes: the recorded run and its replay hashed the same state at every tick, and the second "
        "run the same at every tick it hashed")
