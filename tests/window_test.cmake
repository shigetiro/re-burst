# Runs preburst_port's window from the package with its user directories under OUT_DIR/user, then with bad assignments
# and options:
#   cmake -DPREBURST_PORT=<preburst_port> -DPACKAGE=<preburst.pkg> -DOUT_DIR=<dir> -DLAVAPIPE_ICD=<lavapipe's ICD>
#         -DTICKS=<n> -DVERSION_HEADER=<preburst_version.h> -P window_test.cmake
# Each run is a virtual window (--virtual), which shows nowhere, on SDL's offscreen video driver, through lavapipe's
# Vulkan, with SDL's dummy audio driver: nothing opens on the desktop, the game's sound is mixed but not heard, and
# --user-dir keeps the settings under OUT_DIR/user, never in the player's directories.
#
# The settings round trip: the user directories start empty, and config/settings.toml is written first with a comment,
# the volume at 50 and a key no code registers. The run of --ticks TICKS, in real time, takes --set
# sonar.video.render_scale=1, so lavapipe draws the game's own size. It must exit 0, print the settings file's path,
# and end with one line with at least the limit's ticks (the main loop checks the limit once a frame it presents) and
# the frames the game submitted, which must be one a tick: at least 19 of every 20 ticks, the boot's waits and the
# run's last tick aside. A frame's end that waits a retrace longer than the runtime's tick, as the console's own
# count of retraces did on the host's clock, makes two frames in three ticks and the game plays at two thirds of its
# speed, which a headless run's virtual time does not show. An override is for the run and never a change, so
# afterwards the file must be byte for byte as written, its comment and the unregistered key too. The run's log must
# also be the one file under OUT_DIR/user/logs, with the library's first line, which names the port's version as the
# build wrote it into VERSION_HEADER (cmake/version.cmake) and the importer's, and with no crash report beside it.
#
# A recorded window: --virtual --record for 300 ticks, with its own user directory, must exit 0 with a recording and
# the line of the saves, and the recording's replay, --headless --replay, must exit 0 with the same line: a window's
# run, its calendar the host's and its saves the player's, runs again with no window.
#
# The remembered window: a recorded window that is not virtual, so it remembers (SL_WINDOW_REMEMBER), on the offscreen
# driver, with its own user directory and no settings file. The first run's device script changes a setting of each
# kind the overlay shows, video, overlay and sound, and the port's own, which applies at a tick, resizes the window to
# 1000x700 as a player's drag does, and closes it: the run must exit 0 before --ticks's limit, and the file must then
# hold each value and the window's size. The window first opened at 1280x960, centered on the driver's 1024x768
# display, so its place is partly off it. The second run's script only closes the window: it must exit 0, its log must
# say the window opened as remembered at 1000 x 700, and the file must be as the first run left it but for the place,
# moved as little as keeps the window whole on its display, to 0, 0. A third run the same must leave the file byte for
# byte as the second did, as a run that changes nothing writes nothing.
#
# Bad assignments: with no settings file, --set sonar.audio.volum=30, a key nothing registers, and --set
# sonar.audio.volume=500, a value its setting refuses, must each exit 2 with stderr naming the assignment, before the
# game starts. Bad options: --headless with --virtual, with --user-dir and with --set, --headless without --ticks,
# --input-script in a window that is not recorded, and --record with --replay, must each exit 2 with the usage.
#
# It prints every line it checks. When PACKAGE names no file or there is no lavapipe it prints the line the test's
# SKIP_REGULAR_EXPRESSION matches and returns.
cmake_minimum_required(VERSION 3.25)

foreach(variable IN ITEMS PREBURST_PORT PACKAGE OUT_DIR TICKS VERSION_HEADER)
    if("${${variable}}" STREQUAL "")
        message(FATAL_ERROR "preburst_window: ${variable} is not set")
    endif()
endforeach()
if(NOT EXISTS "${PACKAGE}")
    message("preburst_window: skipped, no package at ${PACKAGE}: ./preburst import writes it")
    return()
endif()
if("${LAVAPIPE_ICD}" STREQUAL "")
    message("preburst_window: skipped, no lavapipe ICD for the offscreen driver's Vulkan")
    return()
endif()

set(user "${OUT_DIR}/user")
set(settings "${user}/config/settings.toml")
set(environment SDL_VIDEO_DRIVER=offscreen SDL_AUDIO_DRIVER=dummy "VK_DRIVER_FILES=${LAVAPIPE_ICD}")

# Runs preburst_port with the arguments given, setting result, output, errors (their last 4000 bytes), the settings
# line, the end lines and their count, ticks and frames, and seconds, the run's time.
macro(run_port)
    string(TIMESTAMP started "%s")
    execute_process(COMMAND "${CMAKE_COMMAND}" -E env ${environment} "${PREBURST_PORT}" --package "${PACKAGE}" ${ARGN}
                    RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE errors TIMEOUT 600)
    string(TIMESTAMP ended "%s")
    math(EXPR seconds "${ended} - ${started}")
    string(LENGTH "${errors}" length)
    if(length GREATER 4000)
        math(EXPR from "${length} - 4000")
        string(SUBSTRING "${errors}" ${from} -1 errors)
    endif()
    string(REGEX MATCH "preburst_port: settings [^\n]*" settings_line "${output}")
    string(REGEX MATCHALL "preburst: [^\n]*" line "${output}")
    list(LENGTH line count)
    set(ticks "")
    set(frames "")
    if(line MATCHES "^preburst: ticks ([0-9]+) frames ([0-9]+) ")
        set(ticks "${CMAKE_MATCH_1}")
        set(frames "${CMAKE_MATCH_2}")
    endif()
endmacro()

# The settings round trip.
file(REMOVE_RECURSE "${user}")
string(CONCAT written "# The player's note: a run that changes no setting leaves it.\n"
       "sonar.audio.volume = 50\nport.later.kept = 1\n")
file(WRITE "${settings}" "${written}")
file(SHA256 "${settings}" before)
run_port(--virtual --ticks ${TICKS} --user-dir "${user}" --set sonar.video.render_scale=1)
message("round trip: exit ${result}, ${seconds} s:\n${settings_line}\n${line}")
if(NOT result EQUAL 0 OR NOT count EQUAL 1 OR ticks STREQUAL "")
    message(FATAL_ERROR "preburst_window: the run did not exit 0 with one line:\n${output}${errors}")
endif()
if(NOT settings_line STREQUAL "preburst_port: settings ${settings}")
    message(FATAL_ERROR "preburst_window: the settings line does not name ${settings}:\n${settings_line}")
endif()
if(ticks LESS TICKS)
    message(FATAL_ERROR "preburst_window: the line has fewer ticks than the limit:\n${line}")
endif()
math(EXPR fewest "${ticks} - ${ticks} / 20")
if(frames LESS fewest)
    message(FATAL_ERROR "preburst_window: ${frames} frames in ${ticks} ticks, fewer than the ${fewest} of a game "
                        "whose frame is one tick: its frame end waits longer than a tick:\n${line}")
endif()
string(FIND "${errors}" "preburst_port: cannot save the settings" at)
if(NOT at EQUAL -1)
    message(FATAL_ERROR "preburst_window: a save of the settings failed:\n${errors}")
endif()
file(SHA256 "${settings}" after)
file(READ "${settings}" kept_text)
message("unchanged settings: ${settings} sha256 ${before} before, ${after} after")
if(NOT after STREQUAL before OR NOT kept_text STREQUAL written)
    message(FATAL_ERROR "preburst_window: a run that changed no setting rewrote the settings file:\n${kept_text}")
endif()

# The log's file.
file(READ "${VERSION_HEADER}" header)
if(NOT header MATCHES "#define PREBURST_VERSION \"([^\"\n]+)\"")
    message(FATAL_ERROR "preburst_window: ${VERSION_HEADER} defines no PREBURST_VERSION:\n${header}")
endif()
set(built "${CMAKE_MATCH_1}")
string(REPLACE "+" "\\+" version "${built}")
file(GLOB logs "${user}/logs/log-*.log")
file(GLOB reports "${user}/logs/crash-*")
list(LENGTH logs log_count)
set(first "")
if(log_count EQUAL 1)
    file(READ "${logs}" log_text)
    string(REGEX MATCH "sonarlib [^\n]* starting for preburst_port, version ${version}, packages preburst [0-9]+" first
                       "${log_text}")
endif()
message("log file: ${logs}: ${first}")
if(NOT log_count EQUAL 1 OR first STREQUAL "" OR NOT reports STREQUAL "")
    message(FATAL_ERROR "preburst_window: the run did not leave one log file under ${user}/logs whose first line names "
                        "the port's version ${built} and the importer's, and no crash report: ${logs} "
                        "${reports}\n${errors}")
endif()

# A recorded window.
set(recording "${OUT_DIR}/window.rec")
file(REMOVE "${recording}")
run_port(--virtual --ticks 300 --user-dir "${OUT_DIR}/recorded" --set sonar.video.render_scale=1 --record
         "${recording}")
string(REGEX MATCH "preburst_saves: [^\n]*" recorded_saves "${output}")
message("recorded window: exit ${result}, ${seconds} s:\n${line}\n${recorded_saves}")
if(NOT result EQUAL 0 OR NOT count EQUAL 1 OR recorded_saves STREQUAL "" OR NOT EXISTS "${recording}")
    message(FATAL_ERROR "preburst_window: the recorded run did not exit 0 with its lines and a recording:\n"
                        "${output}${errors}")
endif()
run_port(--headless --replay "${recording}")
string(REGEX MATCH "preburst_saves: [^\n]*" replayed_saves "${output}")
message("its replay: exit ${result}:\n${line}\n${replayed_saves}")
if(NOT result EQUAL 0 OR NOT count EQUAL 1 OR NOT replayed_saves STREQUAL recorded_saves)
    message(FATAL_ERROR "preburst_window: the replay of the recorded window did not exit 0 with its saves' line:\n"
                        "${output}${errors}")
endif()

# The remembered window.
set(remembered "${OUT_DIR}/remembered")
set(remembered_settings "${remembered}/config/settings.toml")
file(REMOVE_RECURSE "${remembered}")
string(CONCAT changes "# preburst_window's remembered window: what a player changes, then the window closed.\n"
       "30 set sonar.video.sharpness=60\n30 set sonar.ui.toasts=false\n30 set sonar.audio.volume=40\n"
       "30 set port.skip_logos=false\n60 size 1000 700\n120 close\n")
file(WRITE "${OUT_DIR}/remembered_input.txt" "${changes}")
file(WRITE "${OUT_DIR}/closed_input.txt" "120 close\n")
run_port(--ticks 900 --user-dir "${remembered}" --set sonar.video.render_scale=1 --record
         "${OUT_DIR}/remembered.rec" --input-script "${OUT_DIR}/remembered_input.txt")
set(kept "")
if(EXISTS "${remembered_settings}")
    file(READ "${remembered_settings}" kept)
endif()
message("remembered window, changed: exit ${result}, ${seconds} s:\n${line}\n${kept}")
if(NOT result EQUAL 0 OR NOT count EQUAL 1 OR ticks STREQUAL "" OR NOT ticks LESS 900)
    message(FATAL_ERROR "preburst_window: the changing run did not exit 0 with one line at its script's close:\n"
                        "${output}${errors}")
endif()
foreach(held IN ITEMS "\\[sonar.video\\]\n([^[]*\n)?sharpness = 60\n" "\\[sonar.ui\\]\n([^[]*\n)?toasts = false\n"
                      "\\[sonar.audio\\]\n([^[]*\n)?volume = 40\n" "\\[port\\]\n([^[]*\n)?skip_logos = false\n"
                      "\\[sonar.window\\]\n([^[]*\n)?height = 700\n" "\\[sonar.window\\]\n([^[]*\n)?width = 1000\n")
    if(NOT kept MATCHES "${held}")
        message(FATAL_ERROR "preburst_window: the settings file does not hold ${held}:\n${kept}${errors}")
    endif()
endforeach()
# Reopens the remembered window, whose script only closes it, and reads the run's log line of where it opened into
# `opened` and the settings file into `reopened`.
macro(reopen_remembered)
    file(GLOB logs "${remembered}/logs/log-*.log")
    run_port(--ticks 900 --user-dir "${remembered}" --set sonar.video.render_scale=1 --record
             "${OUT_DIR}/remembered.rec" --input-script "${OUT_DIR}/closed_input.txt")
    file(GLOB new_logs "${remembered}/logs/log-*.log")
    list(REMOVE_ITEM new_logs ${logs})
    set(opened "")
    if(new_logs MATCHES "^[^;]+$")
        file(READ "${new_logs}" log_text)
        string(REGEX MATCH "a remembering window opens [^\n]*" opened "${log_text}")
    endif()
    file(READ "${remembered_settings}" reopened)
endmacro()
string(REGEX REPLACE "\nx = -?[0-9]+\ny = -?[0-9]+\n" "\nx = 0\ny = 0\n" moved "${kept}")
reopen_remembered()
message("remembered window, reopened: exit ${result}, ${seconds} s:\n${line}\n${opened}\n${reopened}")
if(NOT result EQUAL 0 OR NOT count EQUAL 1 OR NOT opened MATCHES "^a remembering window opens as remembered, 1000 x 700"
   OR NOT reopened STREQUAL moved)
    message(FATAL_ERROR "preburst_window: the second run did not exit 0 in the remembered window, 1000 x 700, and "
                        "leave the settings as they were with the window whole on its display:\n${output}${errors}")
endif()
file(SHA256 "${remembered_settings}" before)
reopen_remembered()
file(SHA256 "${remembered_settings}" after)
message("remembered window, reopened again: exit ${result}, ${seconds} s:\n${line}\n${opened}\n"
        "${remembered_settings} sha256 ${before} before, ${after} after")
if(NOT result EQUAL 0 OR NOT count EQUAL 1 OR NOT opened MATCHES "^a remembering window opens as remembered, 1000 x 700"
   OR NOT after STREQUAL before)
    message(FATAL_ERROR "preburst_window: the third run did not exit 0 in the remembered window, 1000 x 700, and "
                        "leave the settings byte for byte:\n${output}${errors}")
endif()

# Bad assignments.
file(REMOVE "${settings}")
foreach(assignment IN ITEMS sonar.audio.volum=30 sonar.audio.volume=500)
    run_port(--virtual --ticks 60 --user-dir "${user}" --set ${assignment})
    string(REGEX MATCH "preburst_port: --set [^\n]*" named "${errors}")
    message("bad assignment: exit ${result}: ${named}")
    if(NOT result EQUAL 2 OR NOT named MATCHES "^preburst_port: --set ${assignment}: " OR NOT count EQUAL 0)
        message(FATAL_ERROR "preburst_window: --set ${assignment} did not exit 2 naming it:\n${output}${errors}")
    endif()
endforeach()

# Bad options.
foreach(options IN ITEMS "--headless;--ticks;60;--virtual" "--headless;--ticks;60;--user-dir;${user}"
                         "--headless;--ticks;60;--set;sonar.audio.volume=30" "--headless"
                         "--virtual;--ticks;60;--input-script;${OUT_DIR}/input.txt"
                         "--virtual;--ticks;60;--record;${OUT_DIR}/both.rec;--replay;${OUT_DIR}/window.rec")
    run_port(${options})
    string(FIND "${errors}" "usage: preburst_port" at)
    string(REPLACE "${OUT_DIR}/" "" named "${options}")
    string(REPLACE ";" " " named "${named}")
    message("bad options: exit ${result}: ${named}")
    if(NOT result EQUAL 2 OR at EQUAL -1)
        message(FATAL_ERROR "preburst_window: ${named} did not exit 2 with the usage:\n${errors}")
    endif()
endforeach()
