# Settings changed while the game runs give the frames a start with them gives: each case of CASES
# (tests/live_settings.cases), its settings set at a tick of a run and set back after, against runs started with them
# and without them.
#   cmake [-DNAME=<test>] -DPREBURST_PORT=<preburst_port> -DPACKAGE=<preburst.pkg> -DSCRIPT=<presses> -DSTART=<tick>
#         -DCASES=<cases> -DOUT_DIR=<dir> -DDISPLAY=<width>x<height> -DLAVAPIPE_ICD=<lavapipe's ICD>
#         (-DRUNS=reference | -DGROUP=<k> -DGROUPS=<n>) [-DFLOOR=<episode>:<floor>] -P live_settings_test.cmake
# NAME, preburst_live_settings by default, starts each line it prints. Each run is preburst_port --headless --goldens's
# with SCRIPT's presses and a display of DISPLAY, on the GPU sink with no window, through SDL's offscreen video driver
# and lavapipe's Vulkan, with SDL's dummy audio driver, as tests/goldens_test.cmake's: nothing opens on the desktop.
#
# Case i (from 0) has ten ticks from tick T = START + 10 i, START past SCRIPT's last press. Its settings are set by
# device-script set steps (sonar/dev/input_script.h) at retrace 2 T, a frame being two retraces, so at the boundary of
# tick T, on the game side as a player's change from the overlay is; set back at tick T + 5. A headless run's main
# thread begins the display's frame only at a capture (sonar/dev/goldens.h), as a player's window does at each
# refresh: the capture at frame T + 2, <case>_w1, is a refresh that takes the change, so the frame T + 3, <case>_on,
# is the first the game records after it; so <case>_w2 at T + 7 and <case>_off at T + 8 after the set back.
#
# -DRUNS=reference makes the two runs the groups compare with, in OUT_DIR/live and OUT_DIR/default: live sets every
# case's settings and sets them back in turn, default never sets one, and both capture every case's four frames.
# -DGROUP=<k> -DGROUPS=<n> runs, for each case whose index is k modulo n, a run started with its settings (--set) that
# sets them back at its tick T + 5, in OUT_DIR/<case>, capturing its four frames, and checks, byte for byte, the
# picture of the game's frame (<scene>.ppm) and of the display's window (<scene>.window.ppm):
#   on:        live's <case>_on is the started run's: the change made live draws as a start with it.
#   off:       live's <case>_off is default's: set back live, nothing of it stays.
#   start off: the started run's <case>_off is default's: started with it and set back live, nothing of it stays.
# It prints whether the started run's <case>_on differs from default's, that is whether the case changes this frame at
# all; one that does not passes vacuously. Each run must exit 0 with every scene written and no set step failing. A case
# CASES marks "known" must fail one of its checks, or the test fails: the mark goes when the setting applies live. The
# pictures of a case that passes are removed, those of one that fails kept.
#
# A started run takes its --sets before the render module starts, as a window takes its settings file. A run prints
# what its device cannot draw, as "the GPU has no ray queries", where shadows=rays draws as shadows=medium and
# reflections=rays as reflections=screen, started or live alike.
#
# With FLOOR, each run asks for that floor by --start-floor after SCRIPT's presses (tests/floor_test.cmake's), so the
# cases run where it stands; START must then be past its arrival.
#
# It prints every line it checks. When PACKAGE names no file or there is no lavapipe it prints the line the test's
# SKIP_REGULAR_EXPRESSION matches and returns.
cmake_minimum_required(VERSION 3.25)

if("${NAME}" STREQUAL "")
    set(NAME preburst_live_settings)
endif()
foreach(variable IN ITEMS PREBURST_PORT PACKAGE SCRIPT START CASES OUT_DIR DISPLAY)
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
if(NOT "${RUNS}" STREQUAL "reference" AND ("${GROUP}" STREQUAL "" OR "${GROUPS}" STREQUAL ""))
    message(FATAL_ERROR "${NAME}: give -DRUNS=reference or -DGROUP and -DGROUPS")
endif()

# The cases: each line's name, its settings, their defaults and its mark, less comments and blank lines.
file(STRINGS "${CASES}" lines REGEX "^[^# ]")
set(names "")
set(case_count 0)
foreach(line IN LISTS lines)
    if(NOT line MATCHES "^([a-z0-9_]+) ([^ ]+) back ([^ ]+)( known)?$")
        message(FATAL_ERROR "${NAME}: ${CASES}: not a case: ${line}")
    endif()
    set(name "${CMAKE_MATCH_1}")
    string(REPLACE "," ";" case_on_${name} "${CMAKE_MATCH_2}")
    string(REPLACE "," ";" case_back_${name} "${CMAKE_MATCH_3}")
    set(case_known_${name} FALSE)
    if(NOT "${CMAKE_MATCH_4}" STREQUAL "")
        set(case_known_${name} TRUE)
    endif()
    set(case_index_${name} ${case_count})
    list(APPEND names "${name}")
    math(EXPR case_count "${case_count} + 1")
endforeach()
math(EXPR ticks "${START} + 10 * ${case_count} + 10")

# A frame's key in the scenes file: its number in hex.
function(frame_hex frame out)
    math(EXPR hex "${frame}" OUTPUT_FORMAT HEXADECIMAL)
    string(SUBSTRING "${hex}" 2 -1 hex)
    set(${out} "${hex}" PARENT_SCOPE)
endfunction()

# A case's four scenes' lines, and its set steps, the settings at T and their defaults at T + 5.
function(case_scenes name out)
    math(EXPR tick "${START} + 10 * ${case_index_${name}}")
    set(text "")
    foreach(scene IN ITEMS "w1 2" "on 3" "w2 7" "off 8")
        string(REPLACE " " ";" scene "${scene}")
        list(GET scene 0 suffix)
        list(GET scene 1 offset)
        math(EXPR frame "${tick} + ${offset}")
        frame_hex(${frame} hex)
        string(APPEND text "${name}_${suffix} phase=e frame=${hex}\n")
    endforeach()
    set(${out} "${text}" PARENT_SCOPE)
endfunction()
function(case_steps name with_on out)
    math(EXPR tick "${START} + 10 * ${case_index_${name}}")
    math(EXPR on "2 * ${tick}")
    math(EXPR back "2 * (${tick} + 5)")
    set(text "")
    if(with_on)
        foreach(setting IN LISTS case_on_${name})
            string(APPEND text "${on} set ${setting}\n")
        endforeach()
    endif()
    foreach(setting IN LISTS case_back_${name})
        string(APPEND text "${back} set ${setting}\n")
    endforeach()
    set(${out} "${text}" PARENT_SCOPE)
endfunction()

# One run into dir: SCRIPT's presses then steps, the scenes, and each --set of settings.
function(run label dir steps scenes settings)
    file(REMOVE_RECURSE "${dir}")
    file(MAKE_DIRECTORY "${dir}")
    file(READ "${SCRIPT}" presses)
    file(WRITE "${dir}.input.txt" "${presses}${steps}")
    file(WRITE "${dir}.scenes" "${scenes}")
    string(REGEX MATCHALL "\n" wanted "${scenes}")
    list(LENGTH wanted wanted)
    set(overrides "")
    if(NOT "${FLOOR}" STREQUAL "")
        set(overrides --start-floor "${FLOOR}")
    endif()
    foreach(setting IN LISTS settings)
        list(APPEND overrides --set "${setting}")
    endforeach()
    string(TIMESTAMP started "%s")
    execute_process(COMMAND "${CMAKE_COMMAND}" -E env SDL_VIDEO_DRIVER=offscreen SDL_AUDIO_DRIVER=dummy
                            "VK_DRIVER_FILES=${LAVAPIPE_ICD}" "${PREBURST_PORT}" --package "${PACKAGE}" --headless
                            --ticks ${ticks} --input-script "${dir}.input.txt" --goldens "${dir}.scenes" "${dir}"
                            --display "${DISPLAY}" ${overrides}
                    RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE errors TIMEOUT 900)
    string(TIMESTAMP ended "%s")
    math(EXPR seconds "${ended} - ${started}")
    string(REGEX MATCH "preburst_port: goldens scenes [0-9]+" line "${output}")
    string(REGEX MATCHALL "script: set [^\n]*" failed_sets "${errors}")
    message("${label}: exit ${result}, ${seconds} s: ${line}")
    # What the device cannot draw, so a case it leaves as without the setting says so: rays without ray queries.
    string(REGEX MATCHALL "render: the GPU [^\n]*" device_notes "${errors}")
    list(REMOVE_DUPLICATES device_notes)
    foreach(note IN LISTS device_notes)
        message("${label}: ${note}")
    endforeach()
    string(LENGTH "${errors}" length)
    if(length GREATER 4000)
        math(EXPR from "${length} - 4000")
        string(SUBSTRING "${errors}" ${from} -1 errors)
    endif()
    if(NOT result EQUAL 0 OR NOT line STREQUAL "preburst_port: goldens scenes ${wanted}")
        message(FATAL_ERROR "${NAME}: ${label} did not exit 0 with all ${wanted} scenes:\n${output}${errors}")
    endif()
    if(failed_sets)
        message(FATAL_ERROR "${NAME}: ${label}'s set steps failed:\n${failed_sets}")
    endif()
endfunction()

if("${RUNS}" STREQUAL "reference")
    set(scenes "")
    set(steps "")
    foreach(name IN LISTS names)
        case_scenes(${name} text)
        string(APPEND scenes "${text}")
        case_steps(${name} TRUE text)
        string(APPEND steps "${text}")
    endforeach()
    run(live "${OUT_DIR}/live" "${steps}" "${scenes}" "")
    run(default "${OUT_DIR}/default" "" "${scenes}" "")
    message("${NAME}: ${case_count} cases' frames in ${OUT_DIR}/live and ${OUT_DIR}/default")
    return()
endif()

# Whether two pictures are the same byte for byte.
function(same a b out)
    foreach(file IN ITEMS "${a}" "${b}")
        if(NOT EXISTS "${file}")
            message(FATAL_ERROR "${NAME}: no picture at ${file}")
        endif()
    endforeach()
    file(SHA256 "${a}" hash_a)
    file(SHA256 "${b}" hash_b)
    if(hash_a STREQUAL hash_b)
        set(${out} TRUE PARENT_SCOPE)
    else()
        set(${out} FALSE PARENT_SCOPE)
    endif()
endfunction()

set(failures "")
set(stale "")
set(index 0)
foreach(name IN LISTS names)
    math(EXPR mine "${index} % ${GROUPS}")
    math(EXPR index "${index} + 1")
    if(NOT mine EQUAL GROUP)
        continue()
    endif()
    set(dir "${OUT_DIR}/${name}")
    case_scenes(${name} scenes)
    case_steps(${name} FALSE steps)
    run("${name}" "${dir}" "${steps}" "${scenes}" "${case_on_${name}}")
    set(failed "")
    set(changes "")
    foreach(suffix IN ITEMS ppm window.ppm)
        same("${dir}/${name}_on.${suffix}" "${OUT_DIR}/default/${name}_on.${suffix}" equal)
        if(NOT equal)
            list(APPEND changes "${suffix}")
        endif()
        same("${OUT_DIR}/live/${name}_on.${suffix}" "${dir}/${name}_on.${suffix}" equal)
        if(NOT equal)
            list(APPEND failed "on (${suffix})")
        endif()
        same("${OUT_DIR}/live/${name}_off.${suffix}" "${OUT_DIR}/default/${name}_off.${suffix}" equal)
        if(NOT equal)
            list(APPEND failed "off (${suffix})")
        endif()
        same("${dir}/${name}_off.${suffix}" "${OUT_DIR}/default/${name}_off.${suffix}" equal)
        if(NOT equal)
            list(APPEND failed "start off (${suffix})")
        endif()
    endforeach()
    string(REPLACE ";" ", " settings "${case_on_${name}}")
    if(changes)
        string(REPLACE ";" ", " changes "${changes}")
        set(changes "changes the frame (${changes})")
    else()
        set(changes "changes nothing in this frame")
    endif()
    if(failed)
        string(REPLACE ";" ", " failed "${failed}")
        if(case_known_${name})
            message("${name}: ${settings}, ${changes}: fails, as known: ${failed}")
        else()
            message("${name}: ${settings}, ${changes}: FAILS: ${failed}")
            list(APPEND failures "${name}")
        endif()
        continue()
    endif()
    if(case_known_${name})
        message("${name}: ${settings}, ${changes}: passes, though marked known")
        list(APPEND stale "${name}")
    else()
        message("${name}: ${settings}, ${changes}: passes")
    endif()
    foreach(run_dir IN ITEMS "${dir}" "${OUT_DIR}/live" "${OUT_DIR}/default")
        foreach(suffix IN ITEMS w1 on w2 off)
            file(REMOVE "${run_dir}/${name}_${suffix}.ppm" "${run_dir}/${name}_${suffix}.window.ppm"
                 "${run_dir}/${name}_${suffix}.classes.tsv")
        endforeach()
    endforeach()
endforeach()
if(failures OR stale)
    message(FATAL_ERROR "${NAME}: cases that fail: ${failures}; cases marked known that pass: ${stale}")
endif()
message("${NAME}: group ${GROUP} of ${GROUPS} passes")
