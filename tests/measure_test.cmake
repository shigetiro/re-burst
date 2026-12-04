# The measured runs (adapter/preburst_port.c, --measure; docs/development.md, Measures):
#   cmake -DPREBURST_PORT=<preburst_port> -DPACKAGE=<preburst.pkg> -DSCRIPT=<city_input.txt> -DTICKS=<n> -DFROM=<tick>
#         -DOUT_DIR=<dir> -DLAVAPIPE_ICD=<lavapipe's ICD> -P measure_test.cmake
# Each measured run is preburst_port --headless --ticks TICKS with SCRIPT's presses, --measure --measure-from FROM, on
# the GPU sink with no window, through SDL's offscreen video driver, its dummy audio driver and lavapipe's Vulkan, so
# nothing opens on the desktop and nothing plays. Each must exit 0 with one run line, one measure line, one presents
# line and one pipelines line, and measure the frames from FROM: ticks and draws.
#
# First a run from no pipeline list, --pipeline-list a new file in OUT_DIR, which must write the list. Then a run from
# that list: every pipeline it draws with made from the list before the first frame, specialized ones too, none at a
# submit, no list written, every draw drawn by a specialized pipeline, and each frame presented once, at alpha 1, with
# nothing held, late, dropped or backward. Then the run from the list at a display's rate, 144 Hz and 360 Hz, once
# each: its frames and its dropped ones the frames at no rate over the same ticks, more presents than frames, more at
# 360 Hz than at 144 Hz, none held or backward, no unexplained snap, and the same frames dropped, pairs and snaps at
# both rates.
#
# The game's state along the run (as AC's state_measured_test): the two rates' runs and a run on the null sinks with
# neither --measure nor the GPU (the player's headless run) write --state-trace, the state the console comparison reads,
# a line a game tick; the three files must be the same, and the run lines all the same as the no-rate run's, its draws,
# audio and last frame's hash: a measured run plays the game it measures, whatever the display's rate. (--state-hashes
# would not do: they hash the items' amounts, which the game keeps xor their own address, TItemObject::set_amount, so
# they differ from run to run.) Last, --measure without --headless and the measured options without --measure
# exit 2 with the usage. When there is no package or no lavapipe it prints the line the test's
# SKIP_REGULAR_EXPRESSION matches and returns.
cmake_minimum_required(VERSION 3.25)

if(NOT EXISTS "${PACKAGE}")
    message("preburst_measure: skipped, no package at ${PACKAGE}")
    return()
endif()
if("${LAVAPIPE_ICD}" STREQUAL "")
    message("preburst_measure: skipped, no lavapipe ICD for the offscreen driver's Vulkan")
    return()
endif()
foreach(variable IN ITEMS PREBURST_PORT SCRIPT TICKS FROM OUT_DIR)
    if("${${variable}}" STREQUAL "")
        message(FATAL_ERROR "preburst_measure: ${variable} is not set")
    endif()
endforeach()
include("${CMAKE_CURRENT_LIST_DIR}/run_port.cmake")
file(MAKE_DIRECTORY "${OUT_DIR}")

set(count "[0-9]+")
set(time "${count} ${count} ${count}")
set(measure_pattern "preburst_measure: frames ${count} ticks ${count} game ${time} prepare ${time} present ${time}")
string(APPEND measure_pattern " gpu ${time} draws ${count} calls ${count} pipelines ${count} buffers ${count}")
string(APPEND measure_pattern " textures ${count} storage ${count} pushes ${count}")
set(presents_pattern "preburst_presents: ${count} count ${count} held ${count} late ${count} dropped ${count}")
string(APPEND presents_pattern " backward ${count} pairs ${count} unexplained ${count}")
set(causes none unmatched explicit forget cut all duplicate rotation distance gap auto-cut)
foreach(cause IN LISTS causes)
    string(APPEND presents_pattern " ${cause} ${count}")
endforeach()
set(pipelines_pattern "preburst_pipelines: made ${count} warmed ${count} specialized ${count}")
string(APPEND pipelines_pattern " specialized-warmed ${count} lists ${count} draws-specialized ${count}")
string(APPEND pipelines_pattern " draws-unspecialized ${count}")
set(patterns "${PREBURST_LINE}" "${measure_pattern}" "${presents_pattern}" "${pipelines_pattern}")

# run(<name> <out> <option>...) runs preburst_port headless to TICKS with SCRIPT's presses and the options, on the GPU
# sink when they hold --measure, and fails unless it exits 0 with one line matching each of `patterns` (the run line
# alone without --measure), into the list out in that order.
function(run name out)
    set(wanted ${patterns})
    set(environment SDL_VIDEO_DRIVER=offscreen SDL_AUDIO_DRIVER=dummy)
    if("--measure" IN_LIST ARGN)
        list(APPEND environment "VK_DRIVER_FILES=${LAVAPIPE_ICD}")
    else()
        list(SUBLIST patterns 0 1 wanted)
    endif()
    string(TIMESTAMP started "%s")
    execute_process(COMMAND "${CMAKE_COMMAND}" -E env ${environment} "${PREBURST_PORT}" --package "${PACKAGE}"
                            --headless --ticks "${TICKS}" --input-script "${SCRIPT}" ${ARGN}
                    RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE errors TIMEOUT 1200)
    string(TIMESTAMP ended "%s")
    math(EXPR seconds "${ended} - ${started}")
    set(lines "")
    set(missing FALSE)
    foreach(pattern IN LISTS wanted)
        string(REGEX MATCHALL "(^|\n)${pattern}\n" matches "${output}")
        list(LENGTH matches matched)
        if(NOT matched EQUAL 1)
            set(missing TRUE)
        endif()
        string(STRIP "${matches}" matches)
        list(APPEND lines "${matches}")
    endforeach()
    list(JOIN lines "\n" printed)
    message("${name}: exit ${result}, ${seconds} s:\n${printed}")
    if(NOT result EQUAL 0 OR missing)
        string(LENGTH "${errors}" length)
        if(length GREATER 4000)
            math(EXPR from "${length} - 4000")
            string(SUBSTRING "${errors}" ${from} -1 errors)
        endif()
        preburst_fail("preburst_measure: ${name} did not exit 0 with one line of each:\n${output}${errors}")
    endif()
    set(${out} "${lines}" PARENT_SCOPE)
endfunction()

# field(<line> <field> <out>) sets out to the value after " <field> " in the line.
function(field line name out)
    if(NOT line MATCHES " ${name} ([0-9]+)")
        preburst_fail("preburst_measure: the line has no ${name}:\n${line}")
    endif()
    set(${out} "${CMAKE_MATCH_1}" PARENT_SCOPE)
endfunction()

# fields(<line> <out> <field>...) sets out to the list of "<field> <value>" of each field, in order.
function(fields line out)
    set(pairs "")
    foreach(name IN LISTS ARGN)
        field("${line}" ${name} value)
        list(APPEND pairs "${name} ${value}")
    endforeach()
    set(${out} "${pairs}" PARENT_SCOPE)
endfunction()

# measured(<name> <measure line>) fails unless the run measured the frames from FROM, each tick to TICKS, with draws.
function(measured name line)
    field("${line}" frames frames)
    field("${line}" ticks ticks)
    field("${line}" draws draws)
    math(EXPR wanted "${TICKS} - ${FROM} - 1")
    if(NOT frames GREATER 0 OR NOT ticks GREATER_EQUAL wanted OR NOT draws GREATER 0)
        preburst_fail("preburst_measure: ${name} did not measure the frames from tick ${FROM} with draws:\n${line}")
    endif()
endfunction()

set(list_file "${OUT_DIR}/city.slpc")
file(REMOVE "${list_file}" "${OUT_DIR}/city.slpd")
set(measured_options --measure --measure-from "${FROM}" --pipeline-list "${list_file}")

# From no list: the run writes it.
run("from no list" lines ${measured_options})
list(GET lines 1 measure_line)
list(GET lines 3 pipelines_line)
measured("the run from no list" "${measure_line}")
field("${pipelines_line}" lists lists)
if(NOT lists GREATER 0 OR NOT EXISTS "${list_file}")
    preburst_fail("preburst_measure: the run from no list wrote none:\n${pipelines_line}")
endif()

# From the list: every pipeline made at the start, every draw specialized, each frame presented once.
run("from its list" lines ${measured_options})
list(GET lines 0 run_line)
list(GET lines 1 measure_line)
list(GET lines 2 presents_line)
list(GET lines 3 pipelines_line)
measured("the run from its list" "${measure_line}")
foreach(name IN ITEMS made warmed specialized specialized-warmed lists draws-specialized draws-unspecialized)
    string(REPLACE "-" "_" variable "${name}")
    field("${pipelines_line}" ${name} ${variable})
endforeach()
if(NOT made GREATER 0 OR NOT warmed EQUAL made OR NOT specialized GREATER 0
   OR NOT specialized_warmed EQUAL specialized OR NOT lists EQUAL 0 OR NOT draws_specialized GREATER 0
   OR NOT draws_unspecialized EQUAL 0)
    preburst_fail("preburst_measure: the run from its list made a pipeline the list did not name, wrote a list or "
                  "drew by the general shader:\n${pipelines_line}")
endif()
field("${measure_line}" frames frames)
field("${measure_line}" ticks ticks)
field("${presents_line}" count presents)
fields("${presents_line}" once held late dropped backward)
if(NOT presents_line MATCHES "^preburst_presents: 0 " OR NOT presents EQUAL frames
   OR NOT once STREQUAL "held 0;late 0;dropped 0;backward 0")
    preburst_fail("preburst_measure: the run from its list did not present each frame once, at alpha 1:\n"
                  "${measure_line}\n${presents_line}")
endif()
set(rate_frames "${frames}")
set(rate_ticks "${ticks}")
set(rate_run_line "${run_line}")

# At a display's rate, with the state trace.
set(rate_presents "")
set(rate_snaps "")
foreach(hz IN ITEMS 144 360)
    set(trace "${OUT_DIR}/state_${hz}.txt")
    file(REMOVE "${trace}")
    run("at ${hz} Hz" lines ${measured_options} --present-hz ${hz} --state-trace "${trace}")
    list(GET lines 0 run_line)
    list(GET lines 1 measure_line)
    list(GET lines 2 presents_line)
    if(NOT run_line STREQUAL rate_run_line)
        preburst_fail("preburst_measure: the run at ${hz} Hz played another game than at no rate:\n"
                      "${rate_run_line}\n${run_line}")
    endif()
    if(NOT presents_line MATCHES "^preburst_presents: ${hz} ")
        preburst_fail("preburst_measure: the presents line is not at ${hz} Hz:\n${presents_line}")
    endif()
    field("${measure_line}" frames frames)
    field("${measure_line}" ticks ticks)
    field("${presents_line}" dropped dropped)
    math(EXPR handed "${frames} + ${dropped}")
    if(NOT ticks EQUAL rate_ticks OR NOT handed EQUAL rate_frames)
        preburst_fail("preburst_measure: the run at ${hz} Hz did not take the ${rate_frames} frames over "
                      "${rate_ticks} ticks of the run at no rate:\n${measure_line}\n${presents_line}")
    endif()
    field("${presents_line}" count presents)
    fields("${presents_line}" kept held backward unexplained)
    if(NOT presents GREATER frames OR NOT kept STREQUAL "held 0;backward 0;unexplained 0")
        preburst_fail("preburst_measure: the run at ${hz} Hz presented no frame more than once, held one, went "
                      "backward or snapped unexplained:\n${measure_line}\n${presents_line}")
    endif()
    if(NOT rate_presents STREQUAL "" AND NOT presents GREATER rate_presents)
        preburst_fail("preburst_measure: the run at ${hz} Hz presented no more than ${rate_presents} times:\n"
                      "${presents_line}")
    endif()
    set(rate_presents "${presents}")
    fields("${presents_line}" snaps dropped pairs ${causes})
    list(APPEND rate_snaps "${snaps}")
endforeach()
list(LENGTH causes cause_count)
math(EXPR per_rate "${cause_count} + 2")
list(SUBLIST rate_snaps 0 ${per_rate} at_144)
list(SUBLIST rate_snaps ${per_rate} ${per_rate} at_360)
if(NOT at_144 STREQUAL at_360)
    preburst_fail("preburst_measure: the runs at 144 Hz and 360 Hz dropped or snapped differently:\n"
                  "${at_144}\n${at_360}")
endif()

# The player's headless run: the same run line and state trace as the measured runs'.
set(trace "${OUT_DIR}/state_headless.txt")
file(REMOVE "${trace}")
run("headless" lines --state-trace "${trace}")
if(NOT lines STREQUAL rate_run_line)
    preburst_fail("preburst_measure: the measured runs played another game than the headless run:\n"
                  "${rate_run_line}\n${lines}")
endif()
# A line for each game tick, which stands still while a floor loads: fewer lines than the run's ticks.
file(STRINGS "${trace}" rows)
list(LENGTH rows rows_traced)
math(EXPR ticks_traced "${rows_traced} - 1")
if(ticks_traced LESS 1000)
    preburst_fail("preburst_measure: the headless run traced ${ticks_traced} game ticks only (${trace})")
endif()
file(READ "${trace}" headless)
foreach(hz IN ITEMS 144 360)
    file(READ "${OUT_DIR}/state_${hz}.txt" measured_trace)
    if(NOT measured_trace STREQUAL headless)
        preburst_fail("preburst_measure: the run at ${hz} Hz traced another state than the headless run "
                      "(${OUT_DIR}/state_${hz}.txt, ${trace})")
    endif()
endforeach()
message("state trace: ${ticks_traced} game ticks, the same headless and measured at 144 Hz and 360 Hz")

# The usage: --measure is headless, and its options are its own.
foreach(options IN ITEMS "--measure;--ticks;600" "--headless;--ticks;600;--present-hz;144"
                         "--headless;--ticks;600;--pipeline-list;${list_file}"
                         "--headless;--ticks;600;--measure-from;300" "--headless;--ticks;600;--fps")
    execute_process(COMMAND "${CMAKE_COMMAND}" -E env SDL_VIDEO_DRIVER=offscreen SDL_AUDIO_DRIVER=dummy
                            "${PREBURST_PORT}" --package "${PACKAGE}" ${options}
                    RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE errors TIMEOUT 60)
    message("${options}: exit ${result}")
    if(NOT result EQUAL 2 OR NOT errors MATCHES "usage: preburst_port ")
        preburst_fail("preburst_measure: ${options} did not exit 2 with the usage:\n${output}${errors}")
    endif()
endforeach()
