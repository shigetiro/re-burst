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
# beside it one color along each row (sl-capture compare --uniform-rows), as the frame's clear and a rule the port marks
# to reach the display's edges are; a scene whose line in SCENES gives sides=any has its middle alone compared. The
# threshold, -DTHRESHOLD, is 8 by default: core maps the game's columns onto a wider frame in floats, which moves an
# edge's coverage by a few levels, so the middle is not the same byte for byte. -DSHARE=<fraction>, 0 by default, is
# the share of a scene's middle that may differ by more than the threshold (sl-capture compare --share). At a THRESHOLD
# of 0 each picture must be REFERENCE's byte for byte. -DSETTINGS=<key>=<value>[;...] are the run's --set overrides;
# with sonar.video.widescreen=false among them the display shows the console's frame alone and each picture is 640
# wide, whatever the display's width.
# -DREGIONS=<name>,<x>,<y>,<w>,<h>,<anchor>[;...], rectangles of the game's picture each anchored left, center or right
# as the game's draws there are, compares only those, each at its anchor's place in the wider frame (sl-capture compare
# --region), not the middle and the sides. A THRESHOLD of "changed", for a setting that changes the picture, runs
# twice, and the two runs must be the same byte for byte while at least one scene's picture differs from REFERENCE's:
# the setting reached the draws. It prints each scene's largest difference. With "changed", REGIONS are what the setting
# leaves, each REFERENCE's byte for byte at its place, and -DHIDDEN_CLASSES="<class> ..." names the classes the setting
# hides (sonar.video.hidden_classes): each scene's classes in REFERENCE (<scene>.classes.tsv) hold draws of each, given
# by the kit (reason kit), and run 1's are REFERENCE's byte for byte, the same draws in the same classes, so what its
# pictures lack is those classes' draws. -DEDGE_ROWS="<scene>,<row>,<side> ..." checks that each such row of the scene's
# added columns on that side, left or right, is within THRESHOLD on each channel of the color of the game's picture's
# edge pixel on that side in that row, and that the row's pixel at the display's edge is not the clear, the picture's
# top left pixel: a rule or a strip from the frame's edge reaches the display's. With DISPLAY and no REFERENCE the
# pictures are written and checked as above but not compared.
#
# SCRIPT may name several scripts, -DSCRIPT=<presses>[;...], each one's retraces past the last before's: they are joined
# in their order in OUT_DIR/input.txt, as one run of the presses of each after the last's.
#
# Each run prints the screen's line, "preburst_screen: left <L> right <R> edges <E> over <O> in_scene <I> backdrops
# <K>" (adapter/preburst_port.c), which the test prints too. -DCOUNTS="<name> ..." names those of its counts that
# must be above 0 in each run.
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

# The scripts, joined in one.
list(LENGTH SCRIPT script_count)
if(script_count GREATER 1)
    set(joined "")
    foreach(script IN LISTS SCRIPT)
        file(READ "${script}" presses)
        string(APPEND joined "${presses}")
    endforeach()
    file(MAKE_DIRECTORY "${OUT_DIR}")
    file(WRITE "${OUT_DIR}/input.txt" "${joined}")
    set(SCRIPT "${OUT_DIR}/input.txt")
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
    if(NOT "${REFERENCE}" STREQUAL "" AND "${SL_CAPTURE}" STREQUAL "")
        message(FATAL_ERROR "${NAME}: REFERENCE needs SL_CAPTURE")
    endif()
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
    # With widescreen off the display shows the console's frame alone, its sides bars, and the pictures are 640 wide.
    if("sonar.video.widescreen=false" IN_LIST SETTINGS)
        set(width 640)
    endif()
    if("${THRESHOLD}" STREQUAL "")
        set(THRESHOLD 8)
    endif()
    if("${SHARE}" STREQUAL "")
        set(SHARE 0)
    endif()
    if(NOT "${HIDDEN_CLASSES}" STREQUAL "" AND NOT THRESHOLD STREQUAL "changed")
        message(FATAL_ERROR "${NAME}: HIDDEN_CLASSES needs a THRESHOLD of changed")
    endif()
elseif(NOT "${SETTINGS}${REGIONS}${EDGE_ROWS}${HIDDEN_CLASSES}" STREQUAL "")
    message(FATAL_ERROR "${NAME}: SETTINGS, REGIONS, EDGE_ROWS and HIDDEN_CLASSES need DISPLAY")
endif()
if(NOT "${START_FLOOR}" STREQUAL "")
    list(APPEND display --start-floor "${START_FLOOR}")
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
    # The screen's counts: each COUNTS names above 0.
    string(REGEX MATCH "preburst_screen: [^\n]*" screen "${output}")
    message("run ${run}: ${screen}")
    string(REPLACE " " ";" counts "${COUNTS}")
    foreach(count IN LISTS counts)
        if(NOT screen MATCHES " ${count} ([0-9]+)" OR CMAKE_MATCH_1 EQUAL 0)
            message(FATAL_ERROR "${NAME}: run ${run}'s screen line has no ${count} above 0: ${screen}")
        endif()
    endforeach()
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

# The wider display's pictures against the console's size's: the middle within the threshold, each row of the sides
# one color.
if(NOT "${DISPLAY}" STREQUAL "" AND NOT "${REFERENCE}" STREQUAL "")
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
        # The regions the setting leaves, each REFERENCE's byte for byte.
        if(NOT "${REGIONS}" STREQUAL "")
            set(regions "")
            foreach(region IN LISTS REGIONS)
                list(APPEND regions --region "${region}")
            endforeach()
            execute_process(COMMAND "${SL_CAPTURE}" compare --port-reference "${REFERENCE}" --port "${OUT_DIR}/run1"
                                    --scenes "${SCENES}" --added 0 ${regions} --threshold 0 --share 0
                            RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE errors)
            message("${output}${errors}")
            if(NOT result EQUAL 0)
                message(FATAL_ERROR "${NAME}: the regions are not ${REFERENCE}'s byte for byte: ${SETTINGS} changed "
                                    "them")
            endif()
            message("${NAME}: the regions are ${REFERENCE}'s byte for byte")
        endif()
        # The hidden classes: REFERENCE's draws of each, given by the kit, and run 1's draws and classes REFERENCE's.
        string(REPLACE " " ";" hidden_classes "${HIDDEN_CLASSES}")
        foreach(scene IN LISTS scenes)
            if("${HIDDEN_CLASSES}" STREQUAL "")
                break()
            endif()
            set(reference_classes "${REFERENCE}/${scene}.classes.tsv")
            set(run_classes "${OUT_DIR}/run1/${scene}.classes.tsv")
            foreach(file IN ITEMS "${reference_classes}" "${run_classes}")
                if(NOT EXISTS "${file}")
                    message(FATAL_ERROR "${NAME}: no classes at ${file}")
                endif()
            endforeach()
            file(SHA256 "${reference_classes}" reference)
            file(SHA256 "${run_classes}" hash)
            if(NOT hash STREQUAL reference)
                message(FATAL_ERROR "${NAME}: ${scene}'s draws and classes are not ${REFERENCE}'s:\n${run_classes}")
            endif()
            file(STRINGS "${reference_classes}" rows)
            foreach(class IN LISTS hidden_classes)
                set(found 0)
                foreach(row IN LISTS rows)
                    if(row MATCHES "^[0-9]+\t[0-9]+\t${class}\tkit\t")
                        math(EXPR found "${found} + 1")
                    endif()
                endforeach()
                if(found EQUAL 0)
                    message(FATAL_ERROR "${NAME}: ${scene} in ${REFERENCE} has no ${class} draw the kit classed: "
                                        "${reference_classes}")
                endif()
                message("${scene}: ${found} ${class} draws the kit classed, hidden; its draws and classes "
                        "${REFERENCE}'s")
            endforeach()
        endforeach()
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
            set(sides --added ${added} --uniform-rows)
        endif()
        execute_process(COMMAND "${SL_CAPTURE}" compare --port-reference "${REFERENCE}" --port "${OUT_DIR}/run1"
                                --scenes "${SCENES}" ${sides} --threshold ${THRESHOLD} --share ${SHARE}
                        RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE errors)
        message("${output}${errors}")
        if(NOT result EQUAL 0)
            if("${REGIONS}" STREQUAL "")
                message(FATAL_ERROR "${NAME}: the pictures at ${DISPLAY} are not ${REFERENCE}'s in their middle within "
                                    "${THRESHOLD}, with each row of their sides one color")
            endif()
            message(FATAL_ERROR "${NAME}: the regions at ${DISPLAY} are not ${REFERENCE}'s at their anchors' places "
                                "within ${THRESHOLD}")
        endif()
    endif()
endif()

# The rules' rows: each EDGE_ROWS row of the side's added columns within THRESHOLD of the color of the picture's edge
# pixel in that row, the rule's or the strip's, on each channel, and its pixel at the display's edge not the clear, the
# picture's top left pixel.
function(within_threshold a b out)
    set(near TRUE)
    foreach(channel IN ITEMS 0 2 4)
        string(SUBSTRING "${a}" ${channel} 2 x)
        string(SUBSTRING "${b}" ${channel} 2 y)
        math(EXPR difference "0x${x} - 0x${y}")
        if(difference LESS 0)
            math(EXPR difference "-${difference}")
        endif()
        if(difference GREATER edge_threshold)
            set(near FALSE)
        endif()
    endforeach()
    set(${out} ${near} PARENT_SCOPE)
endfunction()
if(NOT "${EDGE_ROWS}" STREQUAL "")
    math(EXPR left_columns "(${width} - 640) / 2")
    math(EXPR right_columns "${width} - 640 - ${left_columns}")
    if(left_columns EQUAL 0)
        message(FATAL_ERROR "${NAME}: EDGE_ROWS needs a display wider than 640")
    endif()
    set(edge_threshold ${THRESHOLD})
    if(NOT edge_threshold MATCHES "^[0-9]+$")
        message(FATAL_ERROR "${NAME}: EDGE_ROWS needs a THRESHOLD of 0 to 255, not ${THRESHOLD}")
    endif()
    string(REPLACE " " ";" edge_rows "${EDGE_ROWS}")
    foreach(entry IN LISTS edge_rows)
        string(REPLACE "," ";" entry "${entry}")
        list(LENGTH entry fields)
        if(NOT fields EQUAL 3)
            message(FATAL_ERROR "${NAME}: EDGE_ROWS' ${entry} is not <scene>,<row>,<side>")
        endif()
        list(GET entry 0 scene)
        list(GET entry 1 row)
        list(GET entry 2 side)
        if(side STREQUAL "left")
            set(first 0)
            set(count ${left_columns})
            set(edge ${left_columns})
            set(outer 0)
        elseif(side STREQUAL "right")
            math(EXPR first "${left_columns} + 640")
            set(count ${right_columns})
            math(EXPR edge "${first} - 1")
            math(EXPR outer "${width} - 1")
        else()
            message(FATAL_ERROR "${NAME}: EDGE_ROWS' side ${side} is not left or right")
        endif()
        set(picture "${OUT_DIR}/run1/${scene}.ppm")
        math(EXPR row_offset "${header_bytes} + ${row} * ${width} * 3")
        math(EXPR row_bytes "${width} * 3")
        file(READ "${picture}" pixels OFFSET ${row_offset} LIMIT ${row_bytes} HEX)
        file(READ "${picture}" clear OFFSET ${header_bytes} LIMIT 3 HEX)
        math(EXPR digit "${edge} * 6")
        string(SUBSTRING "${pixels}" ${digit} 6 rule)
        math(EXPR digit "${outer} * 6")
        string(SUBSTRING "${pixels}" ${digit} 6 outer_pixel)
        set(far "")
        math(EXPR last "${first} + ${count} - 1")
        foreach(column RANGE ${first} ${last})
            math(EXPR digit "${column} * 6")
            string(SUBSTRING "${pixels}" ${digit} 6 pixel)
            within_threshold("${pixel}" "${rule}" near)
            if(NOT near)
                set(far "${column} is ${pixel}")
                break()
            endif()
        endforeach()
        if(NOT far STREQUAL "" OR outer_pixel STREQUAL clear)
            message(FATAL_ERROR "${NAME}: ${scene}'s row ${row} on the ${side} is not within ${THRESHOLD} of its "
                                "edge's color ${rule} to the display's edge, apart from the clear ${clear}: ${far} "
                                "${picture}")
        endif()
        message("${scene}: row ${row} on the ${side} is within ${THRESHOLD} of its edge's ${rule} to the display's "
                "edge, ${outer_pixel} there")
    endforeach()
endif()
