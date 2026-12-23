# pre:burst: Phantasy Star Online Episode I & II Plus built natively from the pso-decomp decompilation on
# sonarlib (README.md; docs/architecture.md). The decompilation is the submodule decomp/, never edited; sonarlib is
# fetched at the commit pinned below, or taken from a checkout given as SONARLIB_DIR.
cmake_minimum_required(VERSION 3.28)
project(preburst LANGUAGES C CXX)
# The game's units compile with sonar::legacy's flags, as CodeWarrior compiled them, which only GCC's and Clang's own
# drivers take: MSVC and clang-cl would build the game without them.
if(MSVC AND CMAKE_CXX_COMPILER_FRONTEND_VARIANT STREQUAL "MSVC")
    message(FATAL_ERROR "pre:burst builds with GCC or Clang, not MSVC or clang-cl. On Windows: "
                        ".\\preburst build --clang, with LLVM's clang on the PATH, or MinGW's GCC "
                        "(docs/development.md, Hosts)")
endif()
# No file of the port is a C++ module. From CMake 3.28 each C++20 file is scanned for one, which costs a step a file and
# on Ninja 1.13.2 stops the build on an assertion over the scans' dependency files.
set(CMAKE_CXX_SCAN_FOR_MODULES OFF)
# Python runs sonarlib's sl_port and the tests' scripts.
find_package(Python3 3.11 COMPONENTS Interpreter REQUIRED)

set(SONARLIB_DIR "" CACHE PATH "A sonarlib checkout to build against instead of the pinned commit (empty: fetch it)")
set(FETCHCONTENT_SOURCE_DIR_SONARLIB "${SONARLIB_DIR}" CACHE PATH "" FORCE)

option(PREBURST_DREAMCAST
       "Build pre:burst targeting Sega Dreamcast (KallistiOS PowerVR2 PvrDriver under FixedSink, zero shaders, compact RmlUi)"
       OFF)
option(PREBURST_LEGACY_GL1
       "Build pre:burst against sonarlib's legacy fixed-function profile (zero shaders, compact RmlUi fonts)"
       OFF)

# Ray tracing: sonarlib's pinned SDL3 built from source with its ray query patches, so sonar.video.shadows = rays
# traces on a GPU with ray queries. Off (./preburst build --no-rays, or -DPREBURST_RAYS=OFF), an installed SDL 3.2+ is
# taken when there is one and rays draw as shadow maps. On macOS (Metal), Vulkan ray patches do not apply, so rays
# default to OFF. Set as plain variables, which sonarlib's options take over their cache, so a tree configured before
# this option keeps no older choice.
if(APPLE)
    set(_preburst_rays_default OFF)
else()
    set(_preburst_rays_default ON)
endif()
option(PREBURST_RAYS "Build sonarlib's SDL3 from source with its ray query patches (OFF: no ray tracing)"
       ${_preburst_rays_default})
if(PREBURST_DREAMCAST)
    set(PREBURST_RAYS OFF)
    set(SONAR_TARGET_CONSOLE "dreamcast")
    set(SONAR_GPU_PROFILE "legacy")
    set(SONAR_WITH_SDL3 OFF)
    set(SONAR_BUILD_SHADERS OFF)
    set(SONAR_WITH_UI OFF)
    set(SONAR_UI_COMPACT_FONTS ON)
    add_compile_options(-Os -ffunction-sections -fdata-sections -fno-unwind-tables -fno-asynchronous-unwind-tables)
elseif(PREBURST_LEGACY_GL1)
    set(PREBURST_RAYS OFF)
    set(SONAR_GPU_PROFILE "legacy")
    set(SONAR_BUILD_SHADERS OFF)
    set(SONAR_WITH_UI ON)
    set(SONAR_UI_COMPACT_FONTS ON)
endif()
set(SONAR_SDL3_RAYS ${PREBURST_RAYS})
if(PREBURST_RAYS)
    set(SONAR_FETCH_SDL3 ON)
endif()

include(FetchContent)
# By default, track the latest compatible sonarlib release tag in SONARLIB_COMPAT_SERIES (e.g. v0 -> v0.X.Y)
# so patch/minor sonarlib releases are picked up automatically without manual pin bumps. Pass SONARLIB_DIR=<path>
# to build against a local checkout, or SONARLIB_TAG=<tag/sha> to force an exact ref.
set(SONARLIB_GIT_REPOSITORY "https://github.com/team-osp/sonarlib.git" CACHE STRING "sonarlib Git repository")
set(SONARLIB_COMPAT_SERIES "v0" CACHE STRING "Compatible sonarlib release tag series (tracks latest matching release)")
set(SONARLIB_FALLBACK_TAG "v0.4.0" CACHE STRING "Fallback sonarlib tag used when offline")
set(SONARLIB_TAG "" CACHE STRING "Optional explicit sonarlib tag or commit override (empty: latest in series)")
option(SONARLIB_ALLOW_PRERELEASE "Allow pre-release tags (-rc.*) when auto-resolving sonarlib" OFF)

if(SONARLIB_DIR)
    set(_preburst_sonarlib_tag "${SONARLIB_FALLBACK_TAG}")
elseif(SONARLIB_TAG)
    set(_preburst_sonarlib_tag "${SONARLIB_TAG}")
else()
    set(_resolve_args --repo "${SONARLIB_GIT_REPOSITORY}" --series "${SONARLIB_COMPAT_SERIES}" --fallback "${SONARLIB_FALLBACK_TAG}")
    if(SONARLIB_ALLOW_PRERELEASE)
        list(APPEND _resolve_args --allow-prerelease)
    endif()
    execute_process(
        COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/cmake/resolve_sonarlib_tag.py" ${_resolve_args}
        OUTPUT_VARIABLE _preburst_sonarlib_tag
        OUTPUT_STRIP_TRAILING_WHITESPACE
        RESULT_VARIABLE _resolve_rc)
    if(NOT _resolve_rc EQUAL 0 OR NOT _preburst_sonarlib_tag)
        set(_preburst_sonarlib_tag "${SONARLIB_FALLBACK_TAG}")
    endif()
    message(STATUS "pre:burst: resolved sonarlib tag ${_preburst_sonarlib_tag} (series ${SONARLIB_COMPAT_SERIES}.*)")
endif()

FetchContent_Declare(sonarlib
    GIT_REPOSITORY "${SONARLIB_GIT_REPOSITORY}"
    GIT_TAG "${_preburst_sonarlib_tag}"
    EXCLUDE_FROM_ALL)
FetchContent_MakeAvailable(sonarlib)
# Where it came from, for the preburst script's commands that run sl_port.
file(REAL_PATH "${sonarlib_SOURCE_DIR}" PREBURST_SONARLIB_DIR)
file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/sonarlib-dir" "${PREBURST_SONARLIB_DIR}")

include("${sonarlib_SOURCE_DIR}/cmake/SonarPort.cmake")
# The host64 rewrite pass (sonarlib's slport host64 pass): as the build runs, it widens the decompilation's
# integers that hold addresses, and their casts, to the host's pointers. On by default on a 64-bit host; a 32-bit
# target leaves it off (./preburst build --no-host64 or -DPREBURST_HOST64=OFF).
if(CMAKE_SIZEOF_VOID_P EQUAL 8)
    set(preburst_host64_default ON)
else()
    set(preburst_host64_default OFF)
endif()
option(PREBURST_HOST64 "Widen the decompilation's 32-bit address slots to the host's pointers as the build runs"
       ${preburst_host64_default})
# The layout rewrite pass (sonarlib's slport layout pass): it names the field where the decompilation reads a
# structure at a raw offset of the console's layout, and the record where it allocates a size in the console's bytes,
# so the host's compiler lays both out. Any host lays out classes apart from the console, so it is on by default
# everywhere (./preburst build --no-layout or -DPREBURST_LAYOUT=OFF leaves it off).
option(PREBURST_LAYOUT "Name the fields and records the decompilation reads at the console's raw offsets and sizes" ON)
# The convert rewrite pass (sonarlib's slport convert pass): it converts each float the decompilation turns
# into an unsigned 32-bit integer through CodeWarrior's runtime conversion, __cvt_fp2unsigned, and each it turns into a
# signed or narrow integer through sl_fp_fctiwz_i32, the integer of the console's fctiwz, as the console's code did,
# where the host's own conversion of a value out of the type's range is undefined. Each function's counts are proven
# against the console's calls and fctiwz instructions in its object. Any host converts apart from the console, so it is
# on by default everywhere (./preburst build --no-convert or -DPREBURST_CONVERT=OFF leaves it off).
option(PREBURST_CONVERT "Convert the decompilation's floats to integers as the console did" ON)
set(PREBURST_REWRITE "")
if(PREBURST_HOST64)
    list(APPEND PREBURST_REWRITE host64)
endif()
if(PREBURST_LAYOUT)
    list(APPEND PREBURST_REWRITE layout)
endif()
if(PREBURST_CONVERT)
    list(APPEND PREBURST_REWRITE convert)
endif()
execute_process(COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/cmake/bootstrap_decomp.py"
                        --decomp "${CMAKE_CURRENT_SOURCE_DIR}/decomp"
                RESULT_VARIABLE _preburst_bootstrap_rc)
if(NOT _preburst_bootstrap_rc EQUAL 0)
    message(FATAL_ERROR "pre:burst: failed to bootstrap decomp metadata for disc-free build")
endif()
sonar_port_read(PREFIX PREBURST PORT "${CMAKE_CURRENT_SOURCE_DIR}" REWRITE ${PREBURST_REWRITE})
# A target that includes the port's headers, with any more directories after it. The headers come from the rewritten
# tree when a rewrite pass is on, so the target builds once the tree is written.
function(preburst_port_includes target)
    target_include_directories(${target} PRIVATE ${PREBURST_PORT_INCLUDE_DIRS} ${ARGN})
    if(TARGET PREBURST_rewrite)
        add_dependencies(${target} PREBURST_rewrite)
    endif()
endfunction()

# MSL's units the port compiles: its math library, which the game's math calls instead of the host's under
# sonar/legacy/libm.h's names, and rand.c, which the game's rand calls under sonar/legacy/libc.h's. All build as the
# math library's units (SONAR_LEGACY_LIBM_UNIT), which changes nothing in rand.c. MSL's own headers come after the
# game's.
set(PREBURST_MSL_UNITS ${PREBURST_PORT_UNITS})
list(FILTER PREBURST_MSL_UNITS INCLUDE REGEX "^psov3/PowerPC_EABI_Support/")
add_library(preburst_msl OBJECT)
sonar_decomp_add_units(preburst_msl PREFIX PREBURST ROOT "${PREBURST_DECOMP_ROOT}" UNITS ${PREBURST_MSL_UNITS})
target_compile_definitions(preburst_msl PRIVATE SONAR_LEGACY_LIBM_UNIT)
preburst_port_includes(preburst_msl "${PREBURST_DECOMP_ROOT}/libs/PowerPC_EABI_Support/include")
target_link_libraries(preburst_msl PRIVATE sonar::legacy)

# The units the port replaces whole (port.toml, [units] replace), from seam/: MSL's ctype tables and ansi_fp_abs. The
# block of memory the console keeps from one program to the next, which the modem's driver gave, left out with the
# network's stack.
add_library(preburst_seam OBJECT seam/msl_ctype.c seam/msl_ansi_fp.c seam/launch_dol_context.cpp)
preburst_port_includes(preburst_seam)
target_link_libraries(preburst_seam PRIVATE sonar::legacy)
# The store of compiled models (importer/model_store.cpp): its bytes and the package's entry of a unit's models, which
# the importer writes and the load reads, so both link this one unit.
add_library(preburst_model_store STATIC importer/model_store.cpp)
target_include_directories(preburst_model_store PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/importer")
target_compile_features(preburst_model_store PUBLIC cxx_std_20)
target_link_libraries(preburst_model_store PUBLIC sonar::kit_ninja sonar::core)
# The seams the game's overrides call (seam/preburst_seam.h): the game's frame on the render module, its video and
# system set-up (the SDK's render modes, overscan and texture sizes by the dolphin_sdk kit and formats/gc/gx, the copy
# clear and GXInit's reset of what the seams hold), its scene's views in it, its screen's draws on the Ninja kit and the
# textures they read through formats/gc/gx's texture cache, the game's lights and channels' colors as the SDK computes
# them, and the lights and the fog its draws on the kits take, as core's (seam/lights.c), the heap each block of the
# game's operator new and delete belongs to, and the forms of them C++ adds, each through the game's; the boot, which
# runs the game's main, records the phases it enters and boots again for another program, MusyX's sound groups,
# converted through kits/gc/newsyx before MusyX's push, the floors' set rows, stepped from the console's stride to the
# host's, the integrity record the game's integrity check reads instead of the converted files, and the compiled models
# bound to the addresses the game's relocators load them at, read from the store's entries, and the game's chunk-model
# draws on the Ninja kit, of the models bound, and its 3D strips, its particles, trails, lines and fans. They call the
# game's main and MusyX's runtime, so they link only with the game.
add_library(preburst_boot OBJECT seam/frame.c seam/video.c seam/screen.c seam/view.c seam/texture.c seam/heap.c
            seam/new_delete.cpp seam/boot.cpp seam/musyx.c seam/set_rows.c seam/integrity.c seam/models.cpp
            seam/chunk.cpp
            seam/lights.c seam/strip.cpp seam/objects.cpp seam/pool_marks.c seam/distance.cpp)
target_link_libraries(preburst_boot PRIVATE sonar::core sonar::kit_dolphin_os sonar::kit_dolphin_sdk sonar::kit_newsyx
                      sonar::kit_ninja sonar::fmt_gx preburst_model_store
                      $<$<NOT:$<BOOL:${PREBURST_DREAMCAST}>>:${CMAKE_DL_LIBS}>)

# The game's units, with CodeWarrior's spellings and the exact-sim flags from sonar::legacy.
set(PREBURST_GAME_UNITS ${PREBURST_PORT_UNITS})
list(FILTER PREBURST_GAME_UNITS EXCLUDE REGEX "^psov3/PowerPC_EABI_Support/")
add_library(preburst_game OBJECT)
sonar_decomp_add_units(preburst_game PREFIX PREBURST ROOT "${PREBURST_DECOMP_ROOT}" UNITS ${PREBURST_GAME_UNITS})
# seam/ for preburst_seam.h, which the overrides of the seams' calls include.
preburst_port_includes(preburst_game "${CMAKE_CURRENT_SOURCE_DIR}/seam")
# The Dolphin SDK's functions under their own names, from sonarlib's glue, MusyX's full runtime under MusyX's, from
# sonarlib's kits/gc/newsyx, and AVE-TCP's API under its own, from kits/gc/avetcp (sonarlib's Kits and formats guide,
# "NewSyX" and "AVE-TCP").
target_link_libraries(preburst_game PRIVATE sonar::legacy sonar::kit_dolphin_sdk sonar::kit_newsyx sonar::kit_avetcp)
# The game's main, which returns nothing and which C++ on the host would take for the program's, under a name of its
# own for the port's entry to call. Its header declares it too, so every game unit takes the name.
target_compile_definitions(preburst_game PRIVATE main=preburst_game_main)

# Where the game's players stand, read from the game's player_slot_table through its headers for the run's line
# (seam/player.cpp), the floor the game stands on and a test's start floor (seam/floor.cpp), the textures of the
# game's lists the chunk draws take (seam/texlist.cpp), the boot's logos a press ends, read from the game's
# controllers under port.skip_logos (seam/logos.cpp), the game's draw state the draw distance's runs keep and put
# back (seam/draw_state.cpp), and the lights of the scene the game keeps as data, its actors' light objects, for
# core's added lights (seam/scene_lights.cpp), the models' check, which hashes the bound models' bytes the game's
# types lay out (seam/model_check.cpp), whether the game is in an online lobby, from TLobby's statics
# (seam/online_lobby.cpp), and the online flow's server list, made of the game's scenes and windows
# (seam/online_scenes.cpp). They read the game's data, so they link only with the game.
add_library(preburst_players OBJECT seam/player.cpp seam/floor.cpp seam/texlist.cpp seam/windows.cpp seam/logos.cpp
            seam/draw_state.cpp seam/scene_lights.cpp seam/model_check.cpp seam/online_lobby.cpp
            seam/online_scenes.cpp seam/online_split.cpp seam/online_ui.cpp seam/coop_seat.cpp seam/card_ui.cpp
            seam/keyboard.cpp seam/chat_bar.cpp seam/movie.cpp seam/menu_lines.cpp)
preburst_port_includes(preburst_players)
# The game's headers declare its main, which these units take under the game's units' name for it (above).
target_compile_definitions(preburst_players PRIVATE main=preburst_game_main)
target_link_libraries(preburst_players PRIVATE sonar::legacy sonar::core sonar::kit_ninja sonar::kit_dolphin_sdk
                      sonar::kit_card sonar::fmt_card sonar::fmt_sfd)

# Online play's server and Hunter's License (seam/online.cpp; docs/architecture.md, Online play): port.online.server,
# config:servers.toml and each entry's license in user:servers/. It reads nothing of the game's, so its own test
# (preburst_online_store) links it without the game.
add_library(preburst_online OBJECT seam/online.cpp)
target_compile_features(preburst_online PUBLIC cxx_std_20)
target_link_libraries(preburst_online PRIVATE sonar::core)

# The program (adapter/preburst_port.c; docs/architecture.md, The adapter): its main starts sonarlib and the kits,
# mounts the package ./preburst import writes, and runs the game's main on a game thread. ./preburst play runs it on the
# player's package.
add_executable(preburst_port adapter/preburst_port.c)
target_include_directories(preburst_port PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/seam")
target_link_libraries(preburst_port PRIVATE preburst_game preburst_seam preburst_boot preburst_players preburst_msl
                      preburst_online sonar::legacy sonar::kit_dolphin_sdk sonar::kit_newsyx sonar::kit_avetcp)
# The port's version, which its log's first line and a crash report name: the checkout's commit, written into
# preburst_version.h at each build (cmake/version.cmake), and only when it changed, so a build of the same commit
# compiles nothing again.
set(preburst_generated "${CMAKE_CURRENT_BINARY_DIR}/generated")
add_custom_target(preburst_version
                  COMMAND "${CMAKE_COMMAND}" "-DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}"
                          "-DOUT=${preburst_generated}/preburst_version.h"
                          -P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/version.cmake"
                  BYPRODUCTS "${preburst_generated}/preburst_version.h" VERBATIM)
add_dependencies(preburst_port preburst_version)
target_include_directories(preburst_port PRIVATE "${preburst_generated}")

if(NOT PREBURST_DREAMCAST)
    set(_preburst_icon_outputs
        "${preburst_generated}/preburst_icon.h"
        "${preburst_generated}/preburst.ico"
        "${preburst_generated}/preburst.rc"
        "${preburst_generated}/preburst.icns"
        "${preburst_generated}/icons/hicolor/16x16/apps/io.github.teamosp.reburst.png"
        "${preburst_generated}/icons/hicolor/32x32/apps/io.github.teamosp.reburst.png"
        "${preburst_generated}/icons/hicolor/48x48/apps/io.github.teamosp.reburst.png"
        "${preburst_generated}/icons/hicolor/128x128/apps/io.github.teamosp.reburst.png"
        "${preburst_generated}/icons/hicolor/256x256/apps/io.github.teamosp.reburst.png"
        "${preburst_generated}/icons/hicolor/512x512/apps/io.github.teamosp.reburst.png")
    add_custom_command(OUTPUT ${_preburst_icon_outputs}
                       COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/cmake/gen_icons.py"
                               --input "${CMAKE_CURRENT_SOURCE_DIR}/assets/icon.png"
                               --out-dir "${preburst_generated}"
                               --app-id io.github.teamosp.reburst
                       DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/assets/icon.png"
                               "${CMAKE_CURRENT_SOURCE_DIR}/cmake/gen_icons.py"
                       COMMENT "Generating pre:burst icons from assets/icon.png"
                       VERBATIM)
    add_custom_target(preburst_icons DEPENDS ${_preburst_icon_outputs})
    add_library(preburst_desktop OBJECT adapter/preburst_desktop.c)
    target_include_directories(preburst_desktop PRIVATE "${preburst_generated}")
    target_link_libraries(preburst_desktop PRIVATE sonar::core)
    add_dependencies(preburst_desktop preburst_icons)
    target_link_libraries(preburst_port PRIVATE preburst_desktop)
    if(WIN32)
        find_program(_preburst_rc NAMES llvm-windres windres rc llvm-rc)
        if(_preburst_rc)
            enable_language(RC)
            set_source_files_properties("${preburst_generated}/preburst.rc" PROPERTIES GENERATED TRUE)
            target_sources(preburst_port PRIVATE "${preburst_generated}/preburst.rc")
        endif()
    endif()
endif()

# Optional Dreamcast self-boot CDI image target when building with PREBURST_DREAMCAST=ON and mkdcdisc installed.
if(PREBURST_DREAMCAST)
    # Strip C++ exception unwind tables from the 1,577 decomp units (keeps RTTI for dynamic_cast in seams),
    # reclaiming ~1.7 MB of Dreamcast's 16 MB main RAM alongside -Os and --gc-sections.
    target_compile_options(preburst_game PRIVATE $<$<COMPILE_LANGUAGE:CXX>:-fno-exceptions>)
    # Keep hot seam render/texture dispatchers at -O2 even though the game units use -Os for RAM fit.
    set_source_files_properties(seam/screen.c seam/texture.c seam/chunk.cpp seam/strip.cpp seam/view.c PROPERTIES
        COMPILE_OPTIONS "-O2")
    target_link_options(preburst_port PRIVATE -Wl,--gc-sections)
    # KOS's default shlelf.xc has KEEP(*(.eh_frame)), retaining ~232 KiB of dead unwind tables from libstdc++/libgcc
    # even when built with -fno-exceptions. Insert a small GNU ld fragment ahead of .eh_frame_hdr that retains only
    # crtbegin/crtend's sentinel words and discards the rest.
    set(_dc_noeh_ldscript "${CMAKE_CURRENT_BINARY_DIR}/dreamcast-noeh.ld")
    file(WRITE "${_dc_noeh_ldscript}"
        "SECTIONS {\n"
        "  .eh_frame_keep : {\n"
        "    KEEP (*crtbegin*.o(.eh_frame))\n"
        "    KEEP (*crtend*.o(.eh_frame))\n"
        "  }\n"
        "  /DISCARD/ : {\n"
        "    *(.eh_frame)\n"
        "    *(.eh_frame.*)\n"
        "    *(.eh_frame_hdr)\n"
        "    *(.gcc_except_table)\n"
        "    *(.gcc_except_table.*)\n"
        "  }\n"
        "}\n"
        "INSERT BEFORE .eh_frame_hdr;\n")
    target_link_options(preburst_port PRIVATE "-Wl,-T,${_dc_noeh_ldscript}")
    set(PREBURST_DREAMCAST_PACKAGE "${CMAKE_CURRENT_SOURCE_DIR}/build-dreamcast-import/preburst.pkg" CACHE FILEPATH
        "Path to the 32-bit Dreamcast preburst.pkg bundled at /cd/preburst.pkg in preburst-dc.cdi")
    find_program(PREBURST_MKDCDISC mkdcdisc)
    if(PREBURST_MKDCDISC)
        add_custom_target(preburst-dreamcast-cdi
                          COMMAND "${CMAKE_COMMAND}"
                                  "-DMKDCDISC=${PREBURST_MKDCDISC}"
                                  "-DELF=$<TARGET_FILE:preburst_port>"
                                  "-DPACKAGE=${PREBURST_DREAMCAST_PACKAGE}"
                                  "-DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/preburst-dc.cdi"
                                  "-DSTAGING=${CMAKE_CURRENT_BINARY_DIR}/cdroot"
                                  -P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/dreamcast-cdi.cmake"
                          DEPENDS preburst_port
                          COMMENT "Building Dreamcast CDI image with assets: preburst-dc.cdi"
                          VERBATIM)
    else()
        add_custom_target(preburst-dreamcast-cdi
                          COMMAND "${CMAKE_COMMAND}" -E echo
                                  "mkdcdisc not found on PATH; install mkdcdisc from KallistiOS utils to build preburst-dc.cdi"
                          COMMAND "${CMAKE_COMMAND}" -E false
                          DEPENDS preburst_port
                          VERBATIM)
    endif()
endif()

# Desktop/host test suite and disc importer tools are skipped when cross-compiling for Dreamcast.
if(NOT PREBURST_DREAMCAST)
# The boot and the window's path run the package ./preburst import writes (README.md), and are skipped without it, when
# their scripts say so. The boot: preburst_port --headless twice past the title, with tests/boot_input.txt's presses,
# the same line both times. The window's path: preburst_port --virtual, with the user directories under the build tree,
# on SDL's offscreen video driver and dummy audio driver, through lavapipe's Vulkan, so nothing opens on the desktop and
# nothing plays; skipped without lavapipe too. Its log's file is there, with the port's version in its first line.
set(PREBURST_PACKAGE "${CMAKE_CURRENT_SOURCE_DIR}/preburst.pkg" CACHE FILEPATH
    "The package the boot and window tests run")
add_test(NAME preburst_boot
         COMMAND "${CMAKE_COMMAND}" "-DPREBURST_PORT=$<TARGET_FILE:preburst_port>" "-DPACKAGE=${PREBURST_PACKAGE}"
                 "-DSCRIPT=${CMAKE_CURRENT_SOURCE_DIR}/tests/boot_input.txt" -DTICKS=2100
                 -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/boot_test.cmake")
set_tests_properties(preburst_boot PROPERTIES SKIP_REGULAR_EXPRESSION "preburst_boot: skipped, " TIMEOUT 1800)
# The boot's logos (seam/logos.cpp): preburst_port --headless three times to the same tick, the console's boot with
# tests/boot_input.txt's presses; with a press at each logo and port.skip_logos off (tests/logos_off_input.txt), which
# must be the same run; and with it on (tests/logos_input.txt), which must reach the title, and the opening movie it
# then plays, sooner (tests/logos_test.cmake).
add_test(NAME preburst_logos
         COMMAND "${CMAKE_COMMAND}" "-DPREBURST_PORT=$<TARGET_FILE:preburst_port>" "-DPACKAGE=${PREBURST_PACKAGE}"
                 "-DTESTS=${CMAKE_CURRENT_SOURCE_DIR}/tests" -DTICKS=1920
                 -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/logos_test.cmake")
set_tests_properties(preburst_logos PROPERTIES SKIP_REGULAR_EXPRESSION "preburst_logos: skipped, " TIMEOUT 900)
# Seats by press: preburst_port --headless once past the title with tests/seats_input.txt's presses, recorded, two pads
# that take no port until each presses Start, the second first: sl-replay's reading of the recording must connect port
# 0 at the second's press and port 1 at the first's, and the line must show the boot's phases (tests/seats_test.cmake).
add_custom_target(preburst_seats_tool ALL DEPENDS sl-replay)
add_test(NAME preburst_seats
         COMMAND "${CMAKE_COMMAND}" "-DPREBURST_PORT=$<TARGET_FILE:preburst_port>" "-DPACKAGE=${PREBURST_PACKAGE}"
                 "-DSCRIPT=${CMAKE_CURRENT_SOURCE_DIR}/tests/seats_input.txt" -DTICKS=2100
                 "-DSL_REPLAY=$<TARGET_FILE:sl-replay>" "-DOUT_DIR=${CMAKE_CURRENT_BINARY_DIR}/seats"
                 -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/seats_test.cmake")
set_tests_properties(preburst_seats PROPERTIES SKIP_REGULAR_EXPRESSION "preburst_seats: skipped, " TIMEOUT 1800)
# One player who never joins: preburst_port --headless with tests/solo_pad_input.txt's gamepad and
# tests/solo_keyboard_input.txt's keyboard, each seated by press and again by plug: each run reaches the character
# maker, and by press plays the same game as by plug (tests/solo_test.cmake).
add_test(NAME preburst_solo
         COMMAND "${CMAKE_COMMAND}" "-DPREBURST_PORT=$<TARGET_FILE:preburst_port>" "-DPACKAGE=${PREBURST_PACKAGE}"
                 "-DPAD_SCRIPT=${CMAKE_CURRENT_SOURCE_DIR}/tests/solo_pad_input.txt"
                 "-DKEYBOARD_SCRIPT=${CMAKE_CURRENT_SOURCE_DIR}/tests/solo_keyboard_input.txt" -DTICKS=1600
                 "-DOUT_DIR=${CMAKE_CURRENT_BINARY_DIR}/solo" -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/solo_test.cmake")
set_tests_properties(preburst_solo PROPERTIES SKIP_REGULAR_EXPRESSION "preburst_solo: skipped, " TIMEOUT 1800)
# The calendar: preburst_port --headless once, answering YES to the time set's first message with
# tests/calendar_input.txt's presses, which returns to the console's menu: the program ends cleanly, once, and does not
# launch the game again into the same message (tests/calendar_test.cmake).
add_test(NAME preburst_calendar
         COMMAND "${CMAKE_COMMAND}" "-DPREBURST_PORT=$<TARGET_FILE:preburst_port>" "-DPACKAGE=${PREBURST_PACKAGE}"
                 "-DSCRIPT=${CMAKE_CURRENT_SOURCE_DIR}/tests/calendar_input.txt" -DTICKS=2100
                 -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/calendar_test.cmake")
set_tests_properties(preburst_calendar PROPERTIES SKIP_REGULAR_EXPRESSION "preburst_calendar: skipped, " TIMEOUT 900)
# The title's WEBSITE: preburst_port --headless once, choosing it with tests/website_input.txt's presses, which hands
# the console over to the disc's web browser, a program the port does not have: the disc boots again, with a line in
# the log, and the run, which its script drives, ends at that reset instead of panicking (tests/website_test.cmake).
add_test(NAME preburst_website
         COMMAND "${CMAKE_COMMAND}" "-DPREBURST_PORT=$<TARGET_FILE:preburst_port>" "-DPACKAGE=${PREBURST_PACKAGE}"
                 "-DSCRIPT=${CMAKE_CURRENT_SOURCE_DIR}/tests/website_input.txt" -DTICKS=1100
                 -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/website_test.cmake")
set_tests_properties(preburst_website PROPERTIES SKIP_REGULAR_EXPRESSION "preburst_website: skipped, " TIMEOUT 900)
# The character maker: preburst_port --headless twice through the maker to a character saved, with
# tests/menus_input.txt's presses, the same line and card both times; and once to tick 3040, before the confirmation's
# press at retrace 6100, whose card's PSO_CHARACTER the save then changed.
add_test(NAME preburst_maker
         COMMAND "${CMAKE_COMMAND}" "-DPREBURST_PORT=$<TARGET_FILE:preburst_port>" "-DPACKAGE=${PREBURST_PACKAGE}"
                 "-DSCRIPT=${CMAKE_CURRENT_SOURCE_DIR}/tests/menus_input.txt" -DTICKS=3200 -DBEFORE=3040
                 -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/maker_test.cmake")
set_tests_properties(preburst_maker PROPERTIES SKIP_REGULAR_EXPRESSION "preburst_maker: skipped, " TIMEOUT 1800)
# Pioneer 2: preburst_port --headless twice from the boot into the offline game's town, through the principal's opening
# message and a walk, and once to before the walk, with tests/city_input.txt's presses: the same lines both times, the
# offline game's phase to the end, and the player moved by the walk (tests/city_test.cmake).
add_test(NAME preburst_city
         COMMAND "${CMAKE_COMMAND}" "-DPREBURST_PORT=$<TARGET_FILE:preburst_port>" "-DPACKAGE=${PREBURST_PACKAGE}"
                 "-DSCRIPT=${CMAKE_CURRENT_SOURCE_DIR}/tests/city_input.txt" -DTICKS=9000 -DBEFORE=7400
                 -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/city_test.cmake")
set_tests_properties(preburst_city PROPERTIES SKIP_REGULAR_EXPRESSION "preburst_city: skipped, " TIMEOUT 2700)
# The chat's and the main menu's windows in Pioneer 2: preburst_port --headless twice with preburst_city's presses and
# then tests/chat_input.txt's, which open the chat on each of its input modes, its word select among them, and the main
# menu: the same lines both times, the offline game's phase to the end, and more texts drawn than by the walk alone
# (tests/chat_test.cmake).
add_test(NAME preburst_chat
         COMMAND "${CMAKE_COMMAND}" "-DPREBURST_PORT=$<TARGET_FILE:preburst_port>" "-DPACKAGE=${PREBURST_PACKAGE}"
                 "-DCITY_SCRIPT=${CMAKE_CURRENT_SOURCE_DIR}/tests/city_input.txt"
                 "-DSCRIPT=${CMAKE_CURRENT_SOURCE_DIR}/tests/chat_input.txt"
                 "-DOUT_DIR=${CMAKE_CURRENT_BINARY_DIR}/chat" -DTICKS=9800
                 -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/chat_test.cmake")
set_tests_properties(preburst_chat PROPERTIES SKIP_REGULAR_EXPRESSION "preburst_chat: skipped, " TIMEOUT 2700)
# Every model drawn bound at its load: preburst_port --headless into Pioneer 2 as preburst_city's first run, and into
# Forest 1 with tests/forest_input.txt's presses, each with --models-report and --check-models: files found in the
# package, models bound, no entry that failed to read, no draw of a model no load bound and no byte of a bound model
# changed without a seam's report (tests/bind_test.cmake).
add_test(NAME preburst_bind_every_draw
         COMMAND "${CMAKE_COMMAND}" "-DPREBURST_PORT=$<TARGET_FILE:preburst_port>" "-DPACKAGE=${PREBURST_PACKAGE}"
                 "-DCITY_SCRIPT=${CMAKE_CURRENT_SOURCE_DIR}/tests/city_input.txt" -DCITY_TICKS=9000
                 "-DFOREST_SCRIPT=${CMAKE_CURRENT_SOURCE_DIR}/tests/forest_input.txt" -DFOREST_TICKS=9400
                 -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/bind_test.cmake")
set_tests_properties(preburst_bind_every_draw PROPERTIES SKIP_REGULAR_EXPRESSION "preburst_bind_every_draw: skipped, "
                     TIMEOUT 2700)
# A floor of each episode, started on: preburst_port --headless twice to its episode's Pioneer 2 with
# tests/episode<n>_input.txt's presses, asking for the floor by --start-floor, and standing there with --models-report
# and --check-models: the floor and its area reached, no model drawn unbound, no byte of a bound model changed without a
# seam's report and no write a seam took drawn otherwise than the console's, the same lines both times
# (tests/floor_test.cmake). Episode I's is Forest 1; Episode II's is Barba Ray's room, whose boss loads its six
# resources and spawns its crawfish (override/TBoss7DeRolLeC_load_resources.cpp) and whose containers take the second of
# their archives (override/load_ancient_container_resources.cpp). preburst_floor_cave1 is Cave 1, a floor whose scene
# holds gaps, the bytes its root does not reach (docs/architecture.md, The scenes' gaps). preburst_floor_jungle is 2:7,
# the floor that holds the most models while standing: past core's default capacities, which the adapter's
# sl_render_desc raises. The other four are floors that load an archive with a shape motion, or the one whose motion of
# full angle keys is sampled as packed ones: Cave 2 the jellyfish's, bm_fs_obj_kurage.bml, Cave 3 the slimes',
# bm4_ps_ma_body.bml, Vol Opt's room its door's, bm_o_door_vo_ship.bml, and the Seabed's upper floor the dolphin's,
# bm_obj_seabed_dolphin.bml. The Seabed's lower floor, 2:11, loads the dolphin's too and stands, but has no test here
# while it draws a terminal's screen unbound: a tree's child drawn as a tree of its own (TObjComputer::draw_model,
# TObjComputer.cpp:172). preburst_floor_lobby is floor 15, the online lobby, which the game loads offline too: its
# scene, its objects and its set files, the last of the disc's files the importer converts.
foreach(floor IN ITEMS "episode1 1 1:1 1" "episode2 2 2:14 32" "cave1 1 1:3 3" "jungle 2 2:7 25" "cave2 1 1:4 4"
                       "cave3 1 1:5 5" "volopt 1 1:13 13" "seabed_upper 2 2:10 28" "lobby 1 1:15 15")
    string(REPLACE " " ";" floor "${floor}")
    list(GET floor 0 name)
    list(GET floor 1 episode)
    list(GET floor 2 start)
    list(GET floor 3 area)
    add_test(NAME preburst_floor_${name}
             COMMAND "${CMAKE_COMMAND}" -DNAME=preburst_floor_${name}
                     "-DPREBURST_PORT=$<TARGET_FILE:preburst_port>" "-DPACKAGE=${PREBURST_PACKAGE}"
                     "-DSCRIPT=${CMAKE_CURRENT_SOURCE_DIR}/tests/episode${episode}_input.txt" -DTICKS=4500
                     -DFLOOR=${start} -DAREA=${area} -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/floor_test.cmake")
    set_tests_properties(preburst_floor_${name} PROPERTIES
                         SKIP_REGULAR_EXPRESSION "preburst_floor_${name}: skipped, " TIMEOUT 1800)
endforeach()
# A file the importer leaves out on purpose is named with its reason and the game goes on: preburst_port --headless
# once to Episode I's Pioneer 2 and by --start-floor to floor 15, the online lobby, past movie.rel, CRI's Sofdec, which
# the port has no use for: the run ends at its last tick with 0 on the floor, and its log names the file with the
# leave row's reason (tests/left_file_test.cmake). A file left for a later step would stop the game with its name and
# the step; the importer leaves none now that the lobby's files are converted.
add_test(NAME preburst_left_file
         COMMAND "${CMAKE_COMMAND}" -DNAME=preburst_left_file "-DPREBURST_PORT=$<TARGET_FILE:preburst_port>"
                 "-DPACKAGE=${PREBURST_PACKAGE}" "-DSCRIPT=${CMAKE_CURRENT_SOURCE_DIR}/tests/episode1_input.txt"
                 -DTICKS=4500 -DFLOOR=1:15 "-DFILE=movie\\.rel" "-DREASON=native code: CRI's Sofdec"
                 -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/left_file_test.cmake")
set_tests_properties(preburst_left_file PROPERTIES SKIP_REGULAR_EXPRESSION "preburst_left_file: skipped, " TIMEOUT 900)
# A recorded run runs again as it ran: preburst_port --headless with --record and then --replay, past the title with
# --check-models, then by --start-floor to the online lobby, whose replay must arrive in the same tick and end with the
# same frame, then a recording cut to its half, whose replay says so (tests/replay_test.cmake).
add_test(NAME preburst_replay
         COMMAND "${CMAKE_COMMAND}" -DNAME=preburst_replay "-DPREBURST_PORT=$<TARGET_FILE:preburst_port>"
                 "-DPACKAGE=${PREBURST_PACKAGE}" "-DOUT_DIR=${CMAKE_CURRENT_BINARY_DIR}/replay"
                 "-DBOOT=${CMAKE_CURRENT_SOURCE_DIR}/tests/boot_input.txt" -DBOOT_TICKS=2100
                 "-DSCRIPT=${CMAKE_CURRENT_SOURCE_DIR}/tests/episode1_input.txt" -DTICKS=4500 -DFLOOR=1:15
                 "-DPYTHON=${Python3_EXECUTABLE}" -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/replay_test.cmake")
set_tests_properties(preburst_replay PROPERTIES SKIP_REGULAR_EXPRESSION "preburst_replay: skipped, " TIMEOUT 1800)
# The state hashes along a run: preburst_port --headless with preburst_city's presses to tick 7700 in the town,
# recorded, replayed and run again, each with --state-hashes; the replay's file the recorded run's and the second run's
# the start of it, with the host's address randomization on (tests/state_hashes_test.cmake).
add_test(NAME preburst_state_hashes
         COMMAND "${CMAKE_COMMAND}" "-DPREBURST_PORT=$<TARGET_FILE:preburst_port>" "-DPACKAGE=${PREBURST_PACKAGE}"
                 "-DSCRIPT=${CMAKE_CURRENT_SOURCE_DIR}/tests/city_input.txt" -DTICKS=7700
                 "-DOUT_DIR=${CMAKE_CURRENT_BINARY_DIR}/state_hashes"
                 -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/state_hashes_test.cmake")
set_tests_properties(preburst_state_hashes PROPERTIES SKIP_REGULAR_EXPRESSION "preburst_state_hashes: skipped, "
                     TIMEOUT 900)
# Forest 1's first room fought, the way back, the item pack and End game's save: preburst_port --headless twice from the
# boot through all of it with tests/forest_fight_input.txt's presses, the first with --check-models, the same lines both
# times, and once each to before the fight, to Pioneer 2 after it and to after the item pack: experience and meseta
# gained, a drop picked up and Monomates used in between, then a weapon equipped, the Frame taken off and the mag fed,
# and the character saved to the card (tests/forest_test.cmake).
add_test(NAME preburst_forest
         COMMAND "${CMAKE_COMMAND}" "-DPREBURST_PORT=$<TARGET_FILE:preburst_port>" "-DPACKAGE=${PREBURST_PACKAGE}"
                 "-DSCRIPT=${CMAKE_CURRENT_SOURCE_DIR}/tests/forest_fight_input.txt" -DTICKS=16533 -DAFTER=16074
                 -DMIDDLE=14608 -DBEFORE=10323 -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/forest_test.cmake")
set_tests_properties(preburst_forest PROPERTIES SKIP_REGULAR_EXPRESSION "preburst_forest: skipped, " TIMEOUT 1800)
# Local co-op end-to-end (2P Keyboard+Gamepad, 3P, 4P): seats press join-in -> character creation -> Multi Mode ->
# Pioneer 2 (floor 0) -> Forest 1 (floor 1) gameplay, split-screen radar, simultaneous player menus (including P2
# Button Config) -> Save & Quit (TAdMultiSaveGC, phase 7), verified deterministic with --check-models and updated
# PSO_CHARACTER save (tests/coop_test.cmake).
foreach(coop IN ITEMS "2;7000;7150;8510" "3;9150;9300;10660" "4;11300;11450;12810")
    list(GET coop 0 players)
    list(GET coop 1 p2_ticks)
    list(GET coop 2 gp_ticks)
    list(GET coop 3 end_ticks)
    add_test(NAME preburst_coop_${players}p
             COMMAND "${CMAKE_COMMAND}" -DNAME=preburst_coop_${players}p
                     "-DPREBURST_PORT=$<TARGET_FILE:preburst_port>" "-DPACKAGE=${PREBURST_PACKAGE}"
                     "-DSCRIPT=${CMAKE_CURRENT_SOURCE_DIR}/tests/coop_${players}p_input.txt"
                     -DPLAYERS=${players} -DPIONEER2_TICKS=${p2_ticks} -DGAMEPLAY_TICKS=${gp_ticks}
                     -DTICKS=${end_ticks} -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/coop_test.cmake")
    set_tests_properties(preburst_coop_${players}p PROPERTIES
                         SKIP_REGULAR_EXPRESSION "preburst_coop_${players}p: skipped, " TIMEOUT 1800)
endforeach()
# Desktop default seating (`seats shared`) Multi Mode: Keyboard + Gamepad auto-split, immediate back-out restore +
# reverse activity retention, and full 2P Pioneer 2 -> Forest 1 -> menus -> Save & Quit (tests/coop_shared_2p_test.cmake).
add_test(NAME preburst_coop_shared_2p
         COMMAND "${CMAKE_COMMAND}" -DNAME=preburst_coop_shared_2p
                 "-DPREBURST_PORT=$<TARGET_FILE:preburst_port>" "-DPACKAGE=${PREBURST_PACKAGE}"
                 "-DSCRIPT=${CMAKE_CURRENT_SOURCE_DIR}/tests/coop_shared_2p_input.txt"
                 "-DRESTORE_SCRIPT=${CMAKE_CURRENT_SOURCE_DIR}/tests/coop_shared_restore_input.txt"
                 -DPIONEER2_TICKS=7000 -DGAMEPLAY_TICKS=7150 -DTICKS=8510
                 -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/coop_shared_2p_test.cmake")
set_tests_properties(preburst_coop_shared_2p PROPERTIES
                     SKIP_REGULAR_EXPRESSION "preburst_coop_shared_2p: skipped, " TIMEOUT 1800)
# Single-device (`seats shared`, 1 Keyboard only) Multi Mode: P1 never freezes (scrolls, creates character, cancels
# with Escape, backs out with Backspace -> Single Mode Pioneer 2) and live Gamepad hot-plug unlocks P2 into 2P Pioneer 2
# (tests/coop_single_device_test.cmake).
add_test(NAME preburst_coop_single_device
         COMMAND "${CMAKE_COMMAND}" -DNAME=preburst_coop_single_device
                 "-DPREBURST_PORT=$<TARGET_FILE:preburst_port>" "-DPACKAGE=${PREBURST_PACKAGE}"
                 "-DSINGLE_SCRIPT=${CMAKE_CURRENT_SOURCE_DIR}/tests/coop_single_device_input.txt"
                 "-DHOTPLUG_SCRIPT=${CMAKE_CURRENT_SOURCE_DIR}/tests/coop_single_hotplug_input.txt"
                 -DSINGLE_TICKS=5000 -DHOTPLUG_TICKS=7000
                 -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/coop_single_device_test.cmake")
set_tests_properties(preburst_coop_single_device PROPERTIES
                     SKIP_REGULAR_EXPRESSION "preburst_coop_single_device: skipped, " TIMEOUT 1800)
find_file(PREBURST_LAVAPIPE_ICD NAMES lvp_icd.x86_64.json lvp_icd.json PATHS /usr/share/vulkan/icd.d NO_DEFAULT_PATH)
if(NOT PREBURST_LAVAPIPE_ICD)
    set(PREBURST_LAVAPIPE_ICD "")
endif()
add_test(NAME preburst_window
         COMMAND "${CMAKE_COMMAND}" "-DPREBURST_PORT=$<TARGET_FILE:preburst_port>" "-DPACKAGE=${PREBURST_PACKAGE}"
                 "-DOUT_DIR=${CMAKE_CURRENT_BINARY_DIR}/window" "-DLAVAPIPE_ICD=${PREBURST_LAVAPIPE_ICD}" -DTICKS=600
                 "-DVERSION_HEADER=${preburst_generated}/preburst_version.h"
                 -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/window_test.cmake")
set_tests_properties(preburst_window PROPERTIES SKIP_REGULAR_EXPRESSION "preburst_window: skipped, " TIMEOUT 900)
# The title's goldens: preburst_port --headless --goldens twice past the title, with tests/boot_input.txt's presses, on
# the GPU sink through SDL's offscreen video driver and lavapipe's Vulkan: tests/goldens.scenes's logos, agreement, time
# set and title, each picture the same both times and not the clear alone; skipped without the package or lavapipe.
add_test(NAME preburst_goldens
         COMMAND "${CMAKE_COMMAND}" "-DPREBURST_PORT=$<TARGET_FILE:preburst_port>" "-DPACKAGE=${PREBURST_PACKAGE}"
                 "-DSCRIPT=${CMAKE_CURRENT_SOURCE_DIR}/tests/boot_input.txt" -DTICKS=2100
                 "-DSCENES=${CMAKE_CURRENT_SOURCE_DIR}/tests/goldens.scenes"
                 "-DOUT_DIR=${CMAKE_CURRENT_BINARY_DIR}/goldens" "-DLAVAPIPE_ICD=${PREBURST_LAVAPIPE_ICD}"
                 -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/goldens_test.cmake")
set_tests_properties(preburst_goldens PROPERTIES SKIP_REGULAR_EXPRESSION "preburst_goldens: skipped, " TIMEOUT 1800
                                                 FIXTURES_SETUP preburst_goldens_4x3)
# The measured runs: preburst_port --headless --measure on the GPU sink through lavapipe, with preburst_city's presses
# to tick 7700, measured from 7400 in the town: a pipeline list written from no list, then every pipeline made from it
# before the first frame and every draw specialized, then at 144 Hz and 360 Hz, the same game, and its state trace the
# same as the null sinks' run's (tests/measure_test.cmake); skipped without the package or lavapipe.
add_test(NAME preburst_measure
         COMMAND "${CMAKE_COMMAND}" "-DPREBURST_PORT=$<TARGET_FILE:preburst_port>" "-DPACKAGE=${PREBURST_PACKAGE}"
                 "-DSCRIPT=${CMAKE_CURRENT_SOURCE_DIR}/tests/city_input.txt" -DTICKS=7700 -DFROM=7400
                 "-DOUT_DIR=${CMAKE_CURRENT_BINARY_DIR}/measure" "-DLAVAPIPE_ICD=${PREBURST_LAVAPIPE_ICD}"
                 -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/measure_test.cmake")
set_tests_properties(preburst_measure PROPERTIES SKIP_REGULAR_EXPRESSION "preburst_measure: skipped, " TIMEOUT 2700)
# A profile-guided build's training (sonarlib's cmake/SonarProfile.cmake), in a SONAR_PROFILE=GENERATE build alone, by
# ctest -L profile_training (./preburst pgo): tests/forest_input.txt's presses recorded headless, then replayed in
# a virtual window at 2560x1440 on the host's GPU with the limiter at 120 fps, about seven minutes
# (tests/profile_training.cmake); skipped without the package.
set(preburst_training "${CMAKE_COMMAND}" "-DPREBURST_PORT=$<TARGET_FILE:preburst_port>" "-DPACKAGE=${PREBURST_PACKAGE}"
    "-DOUT_DIR=${CMAKE_CURRENT_BINARY_DIR}/profile_training")
sonar_profile_training(preburst_forest
    PREPARE ${preburst_training} -DSTEP=prepare "-DSCRIPT=${CMAKE_CURRENT_SOURCE_DIR}/tests/forest_input.txt"
            -DTICKS=10400 -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/profile_training.cmake"
    COMMAND ${preburst_training} -DSTEP=play -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/profile_training.cmake")
foreach(test IN ITEMS profile_training_preburst_forest_prepare profile_training_preburst_forest)
    if(TEST ${test})
        set_tests_properties(${test} PROPERTIES SKIP_REGULAR_EXPRESSION "preburst_profile_training: skipped, ")
    endif()
endforeach()
# The menus' goldens: the same, with tests/menus_input.txt's presses past the title through the character maker:
# tests/menus.scenes's title menu, game mode, character select, the maker's pages, its confirmation and the episode
# select.
add_test(NAME preburst_menus
         COMMAND "${CMAKE_COMMAND}" -DNAME=preburst_menus "-DPREBURST_PORT=$<TARGET_FILE:preburst_port>"
                 "-DPACKAGE=${PREBURST_PACKAGE}"
                 "-DSCRIPT=${CMAKE_CURRENT_SOURCE_DIR}/tests/menus_input.txt" -DTICKS=3200
                 "-DSCENES=${CMAKE_CURRENT_SOURCE_DIR}/tests/menus.scenes"
                 "-DOUT_DIR=${CMAKE_CURRENT_BINARY_DIR}/menus" "-DLAVAPIPE_ICD=${PREBURST_LAVAPIPE_ICD}"
                 -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/goldens_test.cmake")
set_tests_properties(preburst_menus PROPERTIES SKIP_REGULAR_EXPRESSION "preburst_menus: skipped, " TIMEOUT 1800
                                               FIXTURES_SETUP preburst_menus_4x3)
# Pioneer 2's goldens: the same, with tests/city_input.txt's presses into the offline game, tests/pioneer2.scenes's
# frame of the town with the player's status.
add_test(NAME preburst_pioneer2
         COMMAND "${CMAKE_COMMAND}" -DNAME=preburst_pioneer2 "-DPREBURST_PORT=$<TARGET_FILE:preburst_port>"
                 "-DPACKAGE=${PREBURST_PACKAGE}"
                 "-DSCRIPT=${CMAKE_CURRENT_SOURCE_DIR}/tests/city_input.txt" -DTICKS=7500
                 "-DSCENES=${CMAKE_CURRENT_SOURCE_DIR}/tests/pioneer2.scenes"
                 "-DOUT_DIR=${CMAKE_CURRENT_BINARY_DIR}/pioneer2" "-DLAVAPIPE_ICD=${PREBURST_LAVAPIPE_ICD}"
                 -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/goldens_test.cmake")
set_tests_properties(preburst_pioneer2 PROPERTIES SKIP_REGULAR_EXPRESSION "preburst_pioneer2: skipped, " TIMEOUT 1800
                                                  FIXTURES_SETUP preburst_pioneer2_4x3)
# The loads at 21:9 (1120): tests/city_input.txt's presses through the boot's loads and the floor's load into Pioneer 2,
# tests/load.scenes's pictures written and not compared, since the particles' frames move with the host's load times.
# The run's screen line counts the draws anchored right, the boot's loads' compass, those drawn over the scene, the
# title's sparkles and the floor's load's warp, and the backdrops', the logos' plates, the title's art and the grid's
# tunnel behind the boot's screens.
add_test(NAME preburst_load_wide
         COMMAND "${CMAKE_COMMAND}" -DNAME=preburst_load_wide "-DPREBURST_PORT=$<TARGET_FILE:preburst_port>"
                 "-DPACKAGE=${PREBURST_PACKAGE}" "-DSCRIPT=${CMAKE_CURRENT_SOURCE_DIR}/tests/city_input.txt"
                 -DTICKS=3700 "-DSCENES=${CMAKE_CURRENT_SOURCE_DIR}/tests/load.scenes"
                 "-DOUT_DIR=${CMAKE_CURRENT_BINARY_DIR}/load_wide" "-DLAVAPIPE_ICD=${PREBURST_LAVAPIPE_ICD}"
                 -DDISPLAY=1120x480 "-DCOUNTS=right over backdrops" -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/goldens_test.cmake")
set_tests_properties(preburst_load_wide PROPERTIES SKIP_REGULAR_EXPRESSION "preburst_load_wide: skipped, " TIMEOUT 1800)
# The same scenes once on a wider display, 480 high: the title's at 16:9 (854), the menus' at 21:9 (1120), each the
# runs above in its middle within sl-capture compare's threshold of 8, each row of the columns beside it one color, the
# clear's or a rule's that reaches the display's edge, but in the scenes their lists give sides=any. In the game mode's
# scene, the rules under the headers, at rows 32 on the right and 43 on the left, are their colors to the display's
# edges; in the class select's, the wall's right strip at row 240 is within 8 of its color to the display's right edge.
# With widescreen off the same displays show the console's frame alone, each scene the 4:3 run's byte for byte: the
# backdrops' fills and the rules' reach to the display's sides turn off with it.
# The menus' scenes may each have up to 3 of the middle's 307,200 pixels past the threshold (a share of 0.00001): the
# maker's preview is 3D, drawn in the scene's view, which the wider display widens (Hor+), so its projection is not the
# 4:3 run's, and its floats can put a pixel's center on the other side of a triangle's edge, a pixel the 4:3 run leaves
# to what is behind it (the creation menu's, a toe's tip, by 25).
if(TARGET sl-capture)
    # sonarlib's subdirectory builds its tools only as another target's dependency, so the build makes the one the wide
    # tests run.
    add_custom_target(preburst_test_tools ALL)
    add_dependencies(preburst_test_tools sl-capture)
    # Each: the 4:3 run it compares with, its name, its display's width, its presses, its ticks, the threshold, a
    # setting, or "-", the rows of rules and strips to the display's edges, or "-", and the share of a scene's middle
    # that may be past the threshold. At 150 the centered menus are held at 100, so they are the 4:3 run's bytes.
    # Smoothed text changes the menus' scaled glyphs; text drawn 1:1 reads each texel at its center, where the cubic is
    # the texel.
    set(preburst_menus_edge_rows "game_mode,32,right game_mode,43,left class_select,240,right")
    foreach(wide IN ITEMS "goldens;16x9;854;boot_input.txt;2100;8;-;-;0"
                          "menus;21x9;1120;menus_input.txt;3200;8;-;${preburst_menus_edge_rows};0.00001"
                          "goldens;ws_off;854;boot_input.txt;2100;0;sonar.video.widescreen=false;-;0"
                          "menus;ws_off;1120;menus_input.txt;3200;0;sonar.video.widescreen=false;-;0"
                          "menus;ui150;640;menus_input.txt;3200;0;sonar.video.ui_scale=150;-;0"
                          "menus;smooth_text;640;menus_input.txt;3200;changed;sonar.video.smooth_text=true;-;0")
        list(GET wide 0 run)
        list(GET wide 1 aspect)
        list(GET wide 2 width)
        list(GET wide 3 script)
        list(GET wide 4 ticks)
        list(GET wide 5 threshold)
        list(GET wide 6 setting)
        list(GET wide 7 edge_rows)
        list(GET wide 8 share)
        if(setting STREQUAL "-")
            set(setting "")
        endif()
        if(edge_rows STREQUAL "-")
            set(edge_rows "")
        endif()
        add_test(NAME preburst_${run}_${aspect}
                 COMMAND "${CMAKE_COMMAND}" -DNAME=preburst_${run}_${aspect} "-DPREBURST_PORT=$<TARGET_FILE:preburst_port>"
                         "-DPACKAGE=${PREBURST_PACKAGE}" "-DSCRIPT=${CMAKE_CURRENT_SOURCE_DIR}/tests/${script}"
                         -DTICKS=${ticks} "-DSCENES=${CMAKE_CURRENT_SOURCE_DIR}/tests/${run}.scenes"
                         "-DOUT_DIR=${CMAKE_CURRENT_BINARY_DIR}/${run}_${aspect}"
                         "-DLAVAPIPE_ICD=${PREBURST_LAVAPIPE_ICD}" -DDISPLAY=${width}x480 -DTHRESHOLD=${threshold}
                         "-DSETTINGS=${setting}" "-DEDGE_ROWS=${edge_rows}" -DSHARE=${share}
                         "-DREFERENCE=${CMAKE_CURRENT_BINARY_DIR}/${run}/run1"
                         "-DSL_CAPTURE=$<TARGET_FILE:sl-capture>" -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/goldens_test.cmake")
        set_tests_properties(preburst_${run}_${aspect} PROPERTIES
                             SKIP_REGULAR_EXPRESSION "preburst_${run}_${aspect}: skipped, " TIMEOUT 1800
                             FIXTURES_REQUIRED preburst_${run}_4x3)
    endforeach()
    # The game's windows and the radar at the display's edges (seam/windows.cpp, TRaderMapCore::render's override):
    # Forest 1 at 21:9, the player's status, anchored LEFT and TOP, at the frame's left edge as it is at 4:3, not moved
    # by the 240 columns a centered draw is, and the radar's map, its view tied to the radar's box, and the action
    # palette at the right edge, RIGHT and TOP and RIGHT and BOTTOM; then the flash of the palette's entry A presses,
    # which the game's window layer draws outside the windows and which keeps to the palette; then the main menu opened
    # with Start (tests/hud_menu_input.txt, after tests/forest_input.txt's presses), its column with the status at the
    # left edge and its status display and clock at the right, a block of windows each. Each run is a few seconds past
    # the boot's walk to the forest. Both runs hide the scene's 3D, every class but the HUD's
    # (sonar.video.hidden_classes): behind the windows the wider frame shows more of the scene than the 4:3 one, so the
    # reference is a 4:3 run with the same setting. The two regions are the frame's left and right columns, each
    # anchored to its edge: in each scene each holds the windows' or the radar's draws.
    set(hud_alone "sonar.video.hidden_classes=world,character,sky,water,effect,blob_shadow")
    set(hud_presses "${CMAKE_CURRENT_SOURCE_DIR}/tests/forest_input.txt$<SEMICOLON>")
    string(APPEND hud_presses "${CMAKE_CURRENT_SOURCE_DIR}/tests/hud_menu_input.txt")
    foreach(aspect IN ITEMS 4x3 21x9)
        if(aspect STREQUAL "4x3")
            set(name preburst_hud_corners_4x3)
            set(compare -DDISPLAY=640x480)
        else()
            set(name preburst_hud_corners)
            set(compare -DDISPLAY=1120x480 -DTHRESHOLD=8
                        "-DREGIONS=left,0,0,256,480,left$<SEMICOLON>right,384,64,256,416,right"
                        "-DREFERENCE=${CMAKE_CURRENT_BINARY_DIR}/hud_corners_4x3/run1"
                        "-DSL_CAPTURE=$<TARGET_FILE:sl-capture>")
        endif()
        add_test(NAME ${name}
                 COMMAND "${CMAKE_COMMAND}" -DNAME=${name} "-DPREBURST_PORT=$<TARGET_FILE:preburst_port>"
                         "-DPACKAGE=${PREBURST_PACKAGE}" "-DSCRIPT=${hud_presses}"
                         -DTICKS=9700 "-DSCENES=${CMAKE_CURRENT_SOURCE_DIR}/tests/hud_corners.scenes"
                         "-DOUT_DIR=${CMAKE_CURRENT_BINARY_DIR}/hud_corners_${aspect}"
                         "-DLAVAPIPE_ICD=${PREBURST_LAVAPIPE_ICD}" "-DSETTINGS=${hud_alone}" ${compare}
                         -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/goldens_test.cmake")
        set_tests_properties(${name} PROPERTIES SKIP_REGULAR_EXPRESSION "${name}: skipped, " TIMEOUT 1800)
    endforeach()
    set_tests_properties(preburst_hud_corners_4x3 PROPERTIES FIXTURES_SETUP preburst_hud_4x3)
    set_tests_properties(preburst_hud_corners PROPERTIES FIXTURES_REQUIRED preburst_hud_4x3)
    # The player's status as the main menu opens at a UI scale other than the game's (seam/windows.cpp): at 21:9 and
    # sonar.video.ui_scale 69, the status's HP bar with the menu open (tests/hud_status_open.scenes) where the 4:3 run
    # at that scale draws it with the menu closed (tests/hud_status_closed.scenes), the same presses as
    # preburst_hud_corners': no window of the HUD moves or changes its size as the menu opens. The region is the bar's
    # inside, which lets nothing behind it through.
    foreach(aspect IN ITEMS 4x3 21x9)
        if(aspect STREQUAL "4x3")
            set(name preburst_hud_status_4x3)
            set(compare -DDISPLAY=640x480 "-DSCENES=${CMAKE_CURRENT_SOURCE_DIR}/tests/hud_status_closed.scenes")
        else()
            set(name preburst_hud_status)
            set(compare -DDISPLAY=1120x480 "-DSCENES=${CMAKE_CURRENT_SOURCE_DIR}/tests/hud_status_open.scenes"
                        -DTHRESHOLD=8 "-DREGIONS=hp,84,43,76,2,left"
                        "-DREFERENCE=${CMAKE_CURRENT_BINARY_DIR}/hud_status_4x3/run1"
                        "-DSL_CAPTURE=$<TARGET_FILE:sl-capture>")
        endif()
        add_test(NAME ${name}
                 COMMAND "${CMAKE_COMMAND}" -DNAME=${name} "-DPREBURST_PORT=$<TARGET_FILE:preburst_port>"
                         "-DPACKAGE=${PREBURST_PACKAGE}" "-DSCRIPT=${hud_presses}" -DTICKS=9700
                         "-DOUT_DIR=${CMAKE_CURRENT_BINARY_DIR}/hud_status_${aspect}"
                         "-DLAVAPIPE_ICD=${PREBURST_LAVAPIPE_ICD}"
                         "-DSETTINGS=${hud_alone}$<SEMICOLON>sonar.video.ui_scale=69" ${compare}
                         -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/goldens_test.cmake")
        set_tests_properties(${name} PROPERTIES SKIP_REGULAR_EXPRESSION "${name}: skipped, " TIMEOUT 1800)
    endforeach()
    set_tests_properties(preburst_hud_status_4x3 PROPERTIES FIXTURES_SETUP preburst_hud_status_4x3)
    set_tests_properties(preburst_hud_status PROPERTIES FIXTURES_REQUIRED preburst_hud_status_4x3)
    # The menus' size at a UI scale under the game's (seam/windows.cpp): at 21:9 and sonar.video.ui_scale 69, the main
    # menu's help window at the left edge and its status display at the right, sized apart from the HUD, the 4:3 run's
    # at the game's UI scale (preburst_hud_corners_4x3's menu scene): a menu never draws smaller than the console's.
    # The regions are each window's inside, clear of its frame's edge.
    add_test(NAME preburst_hud_menu_size
             COMMAND "${CMAKE_COMMAND}" -DNAME=preburst_hud_menu_size "-DPREBURST_PORT=$<TARGET_FILE:preburst_port>"
                     "-DPACKAGE=${PREBURST_PACKAGE}" "-DSCRIPT=${hud_presses}" -DTICKS=9700
                     "-DSCENES=${CMAKE_CURRENT_SOURCE_DIR}/tests/hud_status_open.scenes"
                     "-DOUT_DIR=${CMAKE_CURRENT_BINARY_DIR}/hud_menu_size" "-DLAVAPIPE_ICD=${PREBURST_LAVAPIPE_ICD}"
                     "-DSETTINGS=${hud_alone}$<SEMICOLON>sonar.video.ui_scale=69" -DDISPLAY=1120x480 -DTHRESHOLD=8
                     "-DREGIONS=help,24,318,192,128,left$<SEMICOLON>status,306,262,298,148,right"
                     "-DREFERENCE=${CMAKE_CURRENT_BINARY_DIR}/hud_corners_4x3/run1"
                     "-DSL_CAPTURE=$<TARGET_FILE:sl-capture>" -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/goldens_test.cmake")
    set_tests_properties(preburst_hud_menu_size PROPERTIES SKIP_REGULAR_EXPRESSION "preburst_hud_menu_size: skipped, "
                         TIMEOUT 1800 FIXTURES_REQUIRED preburst_hud_4x3)
    # A class hidden (step 17f): Pioneer 2 with sonar.video.hidden_classes=character, the same on two runs, its picture
    # not the 4:3 run's, the player's status the 4:3 run's byte for byte, the 4:3 run's frame holding CHARACTER draws
    # the kit classed, by the import's class table, and the run's draws and classes the 4:3 run's: the CHARACTER draws
    # are what the picture lacks.
    add_test(NAME preburst_class_hidden
             COMMAND "${CMAKE_COMMAND}" -DNAME=preburst_class_hidden "-DPREBURST_PORT=$<TARGET_FILE:preburst_port>"
                     "-DPACKAGE=${PREBURST_PACKAGE}" "-DSCRIPT=${CMAKE_CURRENT_SOURCE_DIR}/tests/city_input.txt"
                     -DTICKS=7500 "-DSCENES=${CMAKE_CURRENT_SOURCE_DIR}/tests/pioneer2.scenes"
                     "-DOUT_DIR=${CMAKE_CURRENT_BINARY_DIR}/class_hidden" "-DLAVAPIPE_ICD=${PREBURST_LAVAPIPE_ICD}"
                     -DDISPLAY=640x480 -DTHRESHOLD=changed "-DSETTINGS=sonar.video.hidden_classes=character"
                     "-DREGIONS=status,0,0,256,117,left" -DHIDDEN_CLASSES=character
                     "-DREFERENCE=${CMAKE_CURRENT_BINARY_DIR}/pioneer2/run1" "-DSL_CAPTURE=$<TARGET_FILE:sl-capture>"
                     -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/goldens_test.cmake")
    set_tests_properties(preburst_class_hidden PROPERTIES SKIP_REGULAR_EXPRESSION "preburst_class_hidden: skipped, "
                                                          TIMEOUT 1800 FIXTURES_REQUIRED preburst_pioneer2_4x3)
endif()
# Local co-op GPU goldens for 2P, 3P, and 4P at 4:3 (640x480, two deterministic runs) and 16:9 (854x480), plus 4P
# 16:9 with ui_scale=125: Forest 1 split-screen gameplay, split-screen radar (Y), and simultaneous player menus.
foreach(coop_g IN ITEMS "2;7650" "3;9800" "4;11950")
    list(GET coop_g 0 players)
    list(GET coop_g 1 g_ticks)
    add_test(NAME preburst_coop_${players}p_4x3
             COMMAND "${CMAKE_COMMAND}" -DNAME=preburst_coop_${players}p_4x3
                     "-DPREBURST_PORT=$<TARGET_FILE:preburst_port>" "-DPACKAGE=${PREBURST_PACKAGE}"
                     "-DSCRIPT=${CMAKE_CURRENT_SOURCE_DIR}/tests/coop_${players}p_input.txt" -DTICKS=${g_ticks}
                     "-DSCENES=${CMAKE_CURRENT_SOURCE_DIR}/tests/coop_${players}p.scenes"
                     "-DOUT_DIR=${CMAKE_CURRENT_BINARY_DIR}/coop_${players}p_4x3"
                     "-DLAVAPIPE_ICD=${PREBURST_LAVAPIPE_ICD}" -DSTART_FLOOR=1:1
                     -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/goldens_test.cmake")
    set_tests_properties(preburst_coop_${players}p_4x3 PROPERTIES
                         SKIP_REGULAR_EXPRESSION "preburst_coop_${players}p_4x3: skipped, " TIMEOUT 1800)
    add_test(NAME preburst_coop_${players}p_16x9
             COMMAND "${CMAKE_COMMAND}" -DNAME=preburst_coop_${players}p_16x9
                     "-DPREBURST_PORT=$<TARGET_FILE:preburst_port>" "-DPACKAGE=${PREBURST_PACKAGE}"
                     "-DSCRIPT=${CMAKE_CURRENT_SOURCE_DIR}/tests/coop_${players}p_input.txt" -DTICKS=${g_ticks}
                     "-DSCENES=${CMAKE_CURRENT_SOURCE_DIR}/tests/coop_${players}p.scenes"
                     "-DOUT_DIR=${CMAKE_CURRENT_BINARY_DIR}/coop_${players}p_16x9"
                     "-DLAVAPIPE_ICD=${PREBURST_LAVAPIPE_ICD}" -DDISPLAY=854x480 -DSTART_FLOOR=1:1
                     -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/goldens_test.cmake")
    set_tests_properties(preburst_coop_${players}p_16x9 PROPERTIES
                         SKIP_REGULAR_EXPRESSION "preburst_coop_${players}p_16x9: skipped, " TIMEOUT 1800
                         FIXTURES_SETUP preburst_coop_${players}p_16x9_fixture)
endforeach()
add_test(NAME preburst_coop_4p_16x9_ui125
         COMMAND "${CMAKE_COMMAND}" -DNAME=preburst_coop_4p_16x9_ui125
                 "-DPREBURST_PORT=$<TARGET_FILE:preburst_port>" "-DPACKAGE=${PREBURST_PACKAGE}"
                 "-DSCRIPT=${CMAKE_CURRENT_SOURCE_DIR}/tests/coop_4p_input.txt" -DTICKS=11950
                 "-DSCENES=${CMAKE_CURRENT_SOURCE_DIR}/tests/coop_4p.scenes"
                 "-DOUT_DIR=${CMAKE_CURRENT_BINARY_DIR}/coop_4p_16x9_ui125"
                 "-DLAVAPIPE_ICD=${PREBURST_LAVAPIPE_ICD}" -DDISPLAY=854x480 -DSTART_FLOOR=1:1
                 "-DSETTINGS=sonar.video.ui_scale=125"
                 -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/goldens_test.cmake")
set_tests_properties(preburst_coop_4p_16x9_ui125 PROPERTIES
                     SKIP_REGULAR_EXPRESSION "preburst_coop_4p_16x9_ui125: skipped, " TIMEOUT 1800
                     FIXTURES_SETUP preburst_coop_4p_16x9_ui125_fixture)
add_test(NAME preburst_coop_saber_visibility
         COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/saber_visibility_test.py"
                 --port "$<TARGET_FILE:preburst_port>" --package "${PREBURST_PACKAGE}"
                 --script "${CMAKE_CURRENT_SOURCE_DIR}/tests/coop_2p_input.txt"
                 --scenes "${CMAKE_CURRENT_SOURCE_DIR}/tests/coop_2p.scenes"
                 --out-dir "${CMAKE_CURRENT_BINARY_DIR}/coop_saber_visibility"
                 --lavapipe-icd "${PREBURST_LAVAPIPE_ICD}")
set_tests_properties(preburst_coop_saber_visibility PROPERTIES
                     SKIP_REGULAR_EXPRESSION "preburst_coop_saber_visibility: skipped, " TIMEOUT 1800)
add_test(NAME preburst_coop_split_layout
         COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/split_layout_test.py"
                 --coop-2p "${CMAKE_CURRENT_BINARY_DIR}/coop_2p_16x9/run1/gameplay.ppm"
                 --coop-3p "${CMAKE_CURRENT_BINARY_DIR}/coop_3p_16x9/run1/gameplay.ppm"
                 --coop-4p-ui125 "${CMAKE_CURRENT_BINARY_DIR}/coop_4p_16x9_ui125/run1/gameplay.ppm")
set_tests_properties(preburst_coop_split_layout PROPERTIES
                     SKIP_REGULAR_EXPRESSION "preburst_coop_split_layout: skipped, " TIMEOUT 120
                     FIXTURES_REQUIRED
                     "preburst_coop_2p_16x9_fixture;preburst_coop_3p_16x9_fixture;preburst_coop_4p_16x9_ui125_fixture")
# Every video setting changed live gives the frames a run started with it gives, and set back live, a run started
# without it's (tests/live_settings_test.cmake, its cases tests/live_settings.cases): Pioneer 2 after tests/
# city_input.txt's walk, at 854x480, a run that sets and sets back each case in turn and a run that sets none, then
# each case's run started with it, in groups.
set(preburst_live_settings_groups 4)
set(preburst_live_settings
    "-DPREBURST_PORT=$<TARGET_FILE:preburst_port>" "-DPACKAGE=${PREBURST_PACKAGE}"
    "-DSCRIPT=${CMAKE_CURRENT_SOURCE_DIR}/tests/city_input.txt" -DSTART=8350
    "-DCASES=${CMAKE_CURRENT_SOURCE_DIR}/tests/live_settings.cases"
    "-DOUT_DIR=${CMAKE_CURRENT_BINARY_DIR}/live_settings" -DDISPLAY=854x480
    "-DLAVAPIPE_ICD=${PREBURST_LAVAPIPE_ICD}")
add_test(NAME preburst_live_settings_runs
         COMMAND "${CMAKE_COMMAND}" -DNAME=preburst_live_settings_runs ${preburst_live_settings} -DRUNS=reference
                 -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/live_settings_test.cmake")
set_tests_properties(preburst_live_settings_runs
                     PROPERTIES SKIP_REGULAR_EXPRESSION "preburst_live_settings_runs: skipped, " TIMEOUT 1800
                                FIXTURES_SETUP preburst_live_settings)
math(EXPR preburst_live_settings_last "${preburst_live_settings_groups} - 1")
foreach(group RANGE ${preburst_live_settings_last})
    add_test(NAME preburst_live_settings_${group}
             COMMAND "${CMAKE_COMMAND}" -DNAME=preburst_live_settings_${group} ${preburst_live_settings}
                     -DGROUP=${group} -DGROUPS=${preburst_live_settings_groups}
                     -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/live_settings_test.cmake")
    set_tests_properties(preburst_live_settings_${group}
                         PROPERTIES SKIP_REGULAR_EXPRESSION "preburst_live_settings_${group}: skipped, " TIMEOUT 1800
                                    FIXTURES_REQUIRED preburst_live_settings)
endforeach()

enable_testing()
# The port's own sources are as clang-format writes them, by .clang-format: the adapter, the seams, the importer and the
# tests. The decompilation, the overrides of its functions, which keep its layout, and its headers are left out. With
# no clang-format of sonarlib's pinned version, there is no test.
sonar_add_format_test(preburst_format EXCLUDE "^decomp/" "^override/" "^include/")
set(PREBURST_SL_PORT "${sonarlib_SOURCE_DIR}/tools/port/sl_port.py")
add_test(NAME preburst_check COMMAND "${Python3_EXECUTABLE}" "${PREBURST_SL_PORT}" --port "${CMAKE_CURRENT_SOURCE_DIR}"
         check)
add_test(NAME preburst_status COMMAND "${Python3_EXECUTABLE}" "${PREBURST_SL_PORT}" --port "${CMAKE_CURRENT_SOURCE_DIR}"
         status)
# Each unit the port compiles preprocesses with its build command and reaches none of the decompilation's stand-ins
# for the host's headers.
add_test(NAME preburst_headers COMMAND "${Python3_EXECUTABLE}" "${PREBURST_SL_PORT}" --port
         "${CMAKE_CURRENT_SOURCE_DIR}" headers
         --out "${CMAKE_CURRENT_BINARY_DIR}/sl_port" "${CMAKE_CURRENT_BINARY_DIR}/compile_commands.json")
# With the host64 pass, no unit, as it compiles from the build's tree, still converts an address through a 32-bit
# integer (sonarlib's Porting guide, The host64 pass). Without it, the test is there but disabled.
add_test(NAME preburst_host64 COMMAND "${Python3_EXECUTABLE}" "${PREBURST_SL_PORT}" --port "${CMAKE_CURRENT_SOURCE_DIR}"
         rewrite
         --out "${CMAKE_CURRENT_BINARY_DIR}/sl_port" --pass host64 --check
         "${CMAKE_CURRENT_BINARY_DIR}/compile_commands.json")
if(NOT PREBURST_HOST64)
    set_tests_properties(preburst_host64 PROPERTIES DISABLED TRUE)
endif()
# With the layout pass, no cast of a variable's address to a larger type reads past the variable, but those port.toml's
# [rewrite.layout] in_bounds names (sonarlib's Porting guide, The layout pass). With the convert pass, each function's
# conversions found are the console's calls, but those [rewrite.convert] reviewed names (The convert pass). It reads the
# build's rewrite cache, so after a build it parses nothing. Without either pass, the test is there but disabled.
set(preburst_rewrite_passes "")
foreach(pass IN LISTS PREBURST_REWRITE)
    list(APPEND preburst_rewrite_passes --pass ${pass})
endforeach()
add_test(NAME preburst_rewrite_faults COMMAND "${Python3_EXECUTABLE}" "${PREBURST_SL_PORT}" --port
         "${CMAKE_CURRENT_SOURCE_DIR}"
         rewrite --out "${CMAKE_CURRENT_BINARY_DIR}/sl_port" ${preburst_rewrite_passes} --faults
         "${CMAKE_CURRENT_BINARY_DIR}/compile_commands.json")
if(NOT PREBURST_LAYOUT AND NOT PREBURST_CONVERT)
    set_tests_properties(preburst_rewrite_faults PROPERTIES DISABLED TRUE)
endif()
# The game's declarations agree from unit to unit, but those tests/declarations.toml lists, each with its reason: GCC's
# LTO joins the game's, MSL's and the seams' bytecode and warns of each name declared with two types and each class
# defined two ways (sonarlib's Porting guide, Declarations that disagree). By Clang, the test is skipped.
sonar_port_declarations(NAME preburst_declarations TARGETS preburst_game preburst_msl preburst_seam preburst_boot
                        preburst_players
                        REVIEWED "${CMAKE_CURRENT_SOURCE_DIR}/tests/declarations.toml")
# No byte-order pun in the game's units, the overrides and the port's seam, adapter and importer units but those
# tests/puns.toml lists, each with its reason, and no entry no finding matches (sonarlib's Porting guide, Byte-order
# puns): a defect is fixed by a portability override, never listed. It parses units in parallel into the build's
# cache, so a build's first run takes a few minutes and the next parses only the units that changed.
sonar_port_puns(NAME preburst_puns SAFE "${CMAKE_CURRENT_SOURCE_DIR}/tests/puns.toml")
set_tests_properties(preburst_puns PROPERTIES TIMEOUT 1800)
# No object of MSL's the port compiles calls the host's math library, read by the toolchain's nm.
set(PREBURST_NM "${CMAKE_NM}")
if(NOT PREBURST_NM)
    set(PREBURST_NM nm)
endif()
set(preburst_libm_list "${CMAKE_CURRENT_BINARY_DIR}/preburst_libm_files.rsp")
file(GENERATE OUTPUT "${preburst_libm_list}" CONTENT "$<JOIN:$<TARGET_OBJECTS:preburst_msl>,\n>\n")
add_test(NAME preburst_libm_check COMMAND "${Python3_EXECUTABLE}" "${PREBURST_SL_PORT}" --port
         "${CMAKE_CURRENT_SOURCE_DIR}" libm --nm "${PREBURST_NM}" "@${preburst_libm_list}")
# No GX on the host: neither the program nor any object or library it links defines or uses a name of GX's, as every
# GX call the game makes is a seam on the kits and nothing stands in for GX under its names (docs/architecture.md, No
# GX). Read by the toolchain's nm, so a stub, a GX state store or an SDK header's FIFO linked back in fails it.
set(preburst_no_gx_list "${CMAKE_CURRENT_BINARY_DIR}/preburst_no_gx_files.rsp")
file(GENERATE OUTPUT "${preburst_no_gx_list}" CONTENT
     "$<TARGET_FILE:preburst_port>\n$<JOIN:$<TARGET_OBJECTS:preburst_game>,\n>\n$<JOIN:$<TARGET_OBJECTS:preburst_seam>,\n>\n$<JOIN:$<TARGET_OBJECTS:preburst_boot>,\n>\n$<JOIN:$<TARGET_OBJECTS:preburst_players>,\n>\n$<JOIN:$<TARGET_OBJECTS:preburst_msl>,\n>\n$<TARGET_FILE:preburst_model_store>\n$<TARGET_FILE:sonar_kit_dolphin_sdk>\n$<TARGET_FILE:sonar_fmt_gx>\n")
add_test(NAME preburst_no_gx COMMAND "${Python3_EXECUTABLE}" "${PREBURST_SL_PORT}" symbols --none "^GX[A-Z]" --nm
         "${PREBURST_NM}" "@${preburst_no_gx_list}")
# The seam audit (sonarlib's sl-seam-audit) over the units this build compiles, against the port's policy
# (seam-policy.toml): every file that names GX is listed with why, none calls it, no entry is stale, and the line is the
# test's (tests/seam_audit_test.cmake). No disc.
add_custom_target(preburst_seam_audit_tool ALL DEPENDS sl-seam-audit)
add_test(NAME preburst_seam_audit
         COMMAND "${CMAKE_COMMAND}" "-DSL_SEAM_AUDIT=$<TARGET_FILE:sl-seam-audit>"
                 "-DPOLICY=${CMAKE_CURRENT_SOURCE_DIR}/seam-policy.toml"
                 "-DCOMMANDS=${CMAKE_BINARY_DIR}/compile_commands.json" "-DROOT=${CMAKE_CURRENT_SOURCE_DIR}"
                 "-DTREE=${CMAKE_CURRENT_BINARY_DIR}/sl_port/tree" "-DOUT=${CMAKE_CURRENT_BINARY_DIR}"
                 -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/seam_audit_test.cmake")
# The whole game in one program (tests/game_main.cpp): it links, every name defined, and its static constructors run as
# it starts; its functions whose results depend on the CPU's byte order give the console's (tests/game_byte_order.cpp);
# those that format numbers through the host's C library give MSL's text (tests/game_formats.cpp); its expressions whose
# order C leaves open take the console's (tests/game_order.cpp); its operator new and delete take each block from the
# heap the seam picks and give it back there (tests/game_heap.cpp); the system file keeps the card's serial number as
# the console's bytes, on cards the test makes in memory (tests/game_card.cpp); CRI's ADX middleware reads ADX streams
# and ACX tables, big-endian, as the console did (tests/game_adx.cpp); and the game's PRS decoder, through the window
# the port gives each thread, reads what formats/prs reads and writes (tests/game_prs.cpp). Each checks streams written
# by the test, and with the player's disc in decomp/orig/GPOE8P, the disc's own files, read through formats/gc/disc
# (tests/disc_image.cpp): three for ADX (preburst_adx_disc) and all 53 PRS files (preburst_prs_disc), each skipped
# without it. With the disc too, the game's two Ninja relocators, with the port's overrides, read each BML the importer
# converts as the console's bytes read (tests/game_ninja.cpp, preburst_ninja_bml_disc), and relocate_data_block_pointers
# each class's shape samples (preburst_ninja_shapes_disc); formats/afs writes each AFS archive of the disc again to its
# bytes, and read_ninja_chunk reads the maker's preview samples from the archive the importer converts as the console's
# bytes read (preburst_ninja_afs_disc). The players' parts pl*.nj, read by read_ninja_chunk into a character's load
# slot, with what each class's parts take of the slot (preburst_ninja_parts_disc), and the NJS_OBJECT files, relocated
# by apply_rel_relocations (preburst_ninja_objects_disc), each as the console's bytes read. Pioneer 2's scene and
# collision, which the importer converts, are read by
# SceneMaterialRoot and CsnGroup after relocate_data_block_pointers, its tables by the game's readers, and its GSLs by
# GslArchiveEntry, each as the console's bytes read (tests/game_scene.cpp, preburst_scene_files); an fmt2 scene the
# test builds, of an indirect record, a scroll of 0x18 bytes and a quaternion motion, the same, and four changes to it
# refused (preburst_scene_fixture). Its set rows, at the
# console's stride on the disc, are stepped into the host's by the quest package readers and the decoration loader
# with the counts and fields the console's had (tests/game_sets.cpp, preburst_set_rows). Its dialogue scripts are read
# by init_quest_script_context with a register file of 256 of the host's QuestValues (tests/game_quest.cpp,
# preburst_area_scripts). The players' and the town NPCs' motions, which the importer converts, decode from the game's
# cipher into the cell it decodes them into and relocate as the console's bytes read (tests/game_motions.cpp,
# preburst_motion_files). The item files, which the importer converts, are read by the game's item types and readers,
# each pointer inside its file and each count within it (tests/game_items.cpp, preburst_item_files), and so are Pioneer
# 2's counters' files, the shops' stock tables, the tekker's rules and the counters' text, with the tekker's and the
# text's readers run on them (preburst_counter_files); the item registry, filled and emptied by the game's own
# functions, holds each item once, in order, where a host's pointers are wider than the console's bytes the game
# counts them by (preburst_item_registry). The tables the areas read, converted or copied, are read by the game's
# types and swaps, each field the console's
# (tests/game_tables.cpp, preburst_table_files). The word select data, which the importer converts, is read by the
# game's WordSelectDataUS and WordSelectDataEU, each pointer inside its file and each count within it
# (tests/game_words.cpp, preburst_word_files). The integrity check reads the importer's record, on a disc the test
# writes and on the package (tests/game_integrity.cpp, preburst_integrity). The compiled models bound to a block of the
# package's file loaded and relocated on the game's heap, and unbound when it is freed (tests/game_models.cpp,
# preburst_bind_unbind), and drawn the same with the block's bodies poisoned after the bind
# (preburst_bind_reads_nothing). The scene's views (seam/view.c) on the null sink, through the game's camera seams and
# the draws' (tests/game_view.cpp, preburst_view_*), and the chunk draws' seam (seam/chunk.cpp) through the game's
# draw_chunk_object, walk and leaf on trees the test compiles and binds (tests/game_chunk.cpp, preburst_chunk_*), and
# the Ginja draws' through draw_ginja_object, draw_ginja_model, Ginja's queue and draw_ginja_model_lists
# (tests/game_ginja.cpp, preburst_ginja_*), and the game's 3D strips' (seam/strip.cpp) through draw_particle_strip,
# draw_trail_strip, draw_line_list and draw_tri_fan_3d (tests/game_strip.cpp, preburst_strip_*), and GX's swaps
# through the game's swap functions (preburst_strip_swap), each check in a process of its own; preburst_strip_hash runs
# its check twice for the same frame hash (tests/strip_hash_test.cmake). The UV scrolls' values, each step the bytes the
# console's own scroll_chunk_plist_uvs, StripBufferPair, scroll_ginja_mesh_uvs and UvScrollBuffer write, over many steps
# and the 16 bits' wraps, and drawn as those bytes (tests/game_chunk.cpp and tests/game_ginja.cpp,
# preburst_uv_scroll_offset, the three checks run by tests/uv_scroll_offset_test.cmake). The material colours' values,
# each write the bytes the console's own set_guard_part_colors, apply_model_color and apply_flash_color store, and many
# stores of 8, 16 and 32 bits, drawn as those bytes, the lists unwritten (tests/game_chunk.cpp,
# preburst_chunk_material_writes). A texture wave's texels, each frame the console's bytes, and their write reaching the
# draws (tests/game_ginja.cpp, preburst_texture_wave_dirty). A shape motion's morph, its weights at many frames the
# console's own key search's and its draws the console's blend's bytes (tests/game_chunk.cpp,
# preburst_shape_motion_morph). The models' check of --check-models on a bound model's bytes (tests/game_ginja.cpp,
# preburst_model_check).
# The lights and the fog the draws on the kits take (seam/lights.c), through the game's light and fog functions
# (tests/game_lights.cpp, preburst_light_world_space, preburst_light_object_owners, preburst_light_spot_attn_kept and
# preburst_fog_from_scene), the lights', channels' and fog's values worked by hand and counted (preburst_light_kept,
# preburst_light_counted, preburst_channel_colors, preburst_fog_kept), and against the SDK's own GXLight.c and
# GXPixel.c, the decomp's, compiled renamed as the oracles (tests/game_light_sdk.c, tests/game_fog_sdk.c,
# preburst_light_sdk, preburst_fog_sdk), each in a process of its own. The video and system set-up (seam/video.c)
# against the SDK's own GXFrameBuf.c and GXTexture.c, compiled the same way (tests/game_frame.cpp,
# tests/game_frame_sdk.c, tests/game_texture_sdk.c, preburst_frame_sdk), and GXInit's reset (preburst_system_init).
# The draws' projection of a point (seam/screen.c) against the SDK's own GXTransform.c, compiled the same way
# (tests/game_view.cpp, tests/game_project_sdk.c, preburst_view_project_sdk).
# The draw distance's seam (seam/distance.cpp) on the game's tests of the screen's edges, an object beside the 4:3
# screen drawn at 16:9 with the game's result kept (tests/game_distance.cpp, preburst_distance_edges), on the
# models' values its drawing runs write (preburst_distance_model_writes), and on what lies near enough to the view to
# light it or shade it (preburst_distance_near_view). Online play's overrides without a server: set_server_info with
# no server chosen answers "cannot resolve" and looks nothing up, and a license the port gives for a server stays out
# of the character's save (tests/game_online.cpp, preburst_online_overrides).
add_executable(preburst_game_test tests/game_main.cpp tests/game_byte_order.cpp tests/game_formats.cpp
               tests/game_order.cpp
               tests/game_heap.cpp tests/game_card.cpp tests/game_adx.cpp tests/game_prs.cpp tests/game_ninja.cpp
               tests/game_scene.cpp
               tests/game_sets.cpp tests/game_quest.cpp tests/game_motions.cpp tests/game_items.cpp
               tests/game_tables.cpp tests/game_words.cpp tests/game_view.cpp
               tests/game_integrity.cpp tests/game_models.cpp tests/game_chunk.cpp tests/game_ginja.cpp
               tests/game_strip.cpp
               tests/disc_image.cpp tests/game_lights.cpp tests/game_light_sdk.c tests/game_fog_sdk.c
               tests/game_frame.cpp tests/game_frame_sdk.c tests/game_texture_sdk.c tests/game_project_sdk.c
               tests/game_distance.cpp tests/game_online.cpp)
# The oracles compile with the SDK's own GXVert.h, whose write-gather pipe each renames to its own, ahead of the port's
# (include/dolphin/gx/GXVert.h, which has none); GXTransform.c's three matrix writers include the console's
# paired-single assembly (orig_asm), which the projection's oracle never runs: the build gives them empty files.
file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/sdk_oracle/dolphin/gx/GXVert.h"
     CONTENT "#include \"${PREBURST_DECOMP_ROOT}/libs/dolphin/include/dolphin/gx/GXVert.h\"\n")
foreach(writer IN ITEMS WriteMTXPS4x3 WriteMTXPS3x3from3x4 WriteMTXPS4x2)
    file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/sdk_oracle/orig_asm/gx/GXTransform/${writer}.inc" CONTENT "")
endforeach()
set_source_files_properties(tests/game_light_sdk.c tests/game_fog_sdk.c tests/game_frame_sdk.c
                            tests/game_texture_sdk.c tests/game_project_sdk.c PROPERTIES INCLUDE_DIRECTORIES
                            "${PREBURST_DECOMP_ROOT}/libs/dolphin/src;${CMAKE_CURRENT_BINARY_DIR}/sdk_oracle")
target_compile_definitions(preburst_game_test
                           PRIVATE PREBURST_INTEGRITY_DIR="${CMAKE_CURRENT_BINARY_DIR}/tmp/preburst_integrity")
preburst_port_includes(preburst_game_test "${CMAKE_CURRENT_SOURCE_DIR}/seam")
target_link_libraries(preburst_game_test PRIVATE preburst_game preburst_seam preburst_boot preburst_players
                      preburst_msl preburst_online sonar::legacy
                      sonar::kit_dolphin_sdk
                      sonar::kit_newsyx sonar::kit_avetcp sonar::fmt_disc sonar::fmt_prs sonar::fmt_afs sonar::fmt_gx
                          preburst_import_lib)
add_test(NAME preburst_link COMMAND preburst_game_test)
add_test(NAME preburst_byte_order COMMAND preburst_game_test byte_order)
add_test(NAME preburst_formats COMMAND preburst_game_test formats)
add_test(NAME preburst_order COMMAND preburst_game_test order)
add_test(NAME preburst_heap COMMAND preburst_game_test heap)
add_test(NAME preburst_card_serial COMMAND preburst_game_test card_serial)
add_test(NAME preburst_card_character_import COMMAND preburst_game_test card_character_import)
add_test(NAME preburst_item_registry COMMAND preburst_game_test item_registry)
add_test(NAME preburst_adx COMMAND preburst_game_test adx)
add_test(NAME preburst_adx_disc COMMAND preburst_game_test adx_disc "${CMAKE_CURRENT_SOURCE_DIR}/decomp/orig/GPOE8P")
set_tests_properties(preburst_adx PROPERTIES TIMEOUT 60)
add_test(NAME preburst_prs COMMAND preburst_game_test prs)
add_test(NAME preburst_scene_fixture COMMAND preburst_game_test scene_fixture)
foreach(check IN ITEMS clear_stretch scene_before_2d ids_stable split_tiles hor_plus no_empty shadow_map capture_rect
                       pass_ids hud_anchors particles_unordered project_sdk loading_star_bounds)
    add_test(NAME preburst_view_${check} COMMAND preburst_game_test view_${check})
endforeach()
foreach(check IN ITEMS one_call_per_tree hidden_node nested_draw ids_stable object_owners no_cpu_vertices
                       shape_blend shape_motion written_values material_writes swap code_tree)
    add_test(NAME preburst_chunk_${check} COMMAND preburst_game_test chunk_${check})
endforeach()
foreach(check IN ITEMS queue_one_call texture_matrix4 post_stages lists_mask ids_stable lights_fog radar_view
                       written_values swap)
    add_test(NAME preburst_ginja_${check} COMMAND preburst_game_test ginja_${check})
endforeach()
foreach(check IN ITEMS light_world_space light_object_owners light_spot_attn_kept light_kept light_counted
                       channel_colors light_sdk fog_from_scene fog_kept fog_sdk frame_sdk system_init)
    add_test(NAME preburst_${check} COMMAND preburst_game_test ${check})
endforeach()
foreach(check IN ITEMS families two_stages swap ids_stable)
    add_test(NAME preburst_strip_${check} COMMAND preburst_game_test strip_${check})
endforeach()
add_test(NAME preburst_distance_edges COMMAND preburst_game_test distance_edges)
add_test(NAME preburst_distance_model_writes COMMAND preburst_game_test distance_model_writes)
add_test(NAME preburst_distance_near_view COMMAND preburst_game_test distance_near_view)
add_test(NAME preburst_texture_wave_dirty COMMAND preburst_game_test texture_wave_dirty)
add_test(NAME preburst_shape_motion_morph COMMAND preburst_game_test shape_motion_morph)
add_test(NAME preburst_model_check COMMAND preburst_game_test model_check)
add_test(NAME preburst_online_overrides COMMAND preburst_game_test online_overrides)
add_test(NAME preburst_strip_hash COMMAND "${CMAKE_COMMAND}" -DGAME_TEST=$<TARGET_FILE:preburst_game_test>
                                          -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/strip_hash_test.cmake")
add_test(NAME preburst_uv_scroll_offset COMMAND "${CMAKE_COMMAND}" -DGAME_TEST=$<TARGET_FILE:preburst_game_test>
                                               -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/uv_scroll_offset_test.cmake")
add_test(NAME preburst_prs_disc COMMAND preburst_game_test prs_disc "${CMAKE_CURRENT_SOURCE_DIR}/decomp/orig/GPOE8P")
add_test(NAME preburst_ninja_bml_disc COMMAND preburst_game_test ninja_bml_disc
         "${CMAKE_CURRENT_SOURCE_DIR}/decomp/orig/GPOE8P")
add_test(NAME preburst_ninja_shapes_disc COMMAND preburst_game_test ninja_shapes_disc
                                            "${CMAKE_CURRENT_SOURCE_DIR}/decomp/orig/GPOE8P")
add_test(NAME preburst_ninja_afs_disc COMMAND preburst_game_test ninja_afs_disc
         "${CMAKE_CURRENT_SOURCE_DIR}/decomp/orig/GPOE8P")
add_test(NAME preburst_ninja_parts_disc COMMAND preburst_game_test ninja_parts_disc
         "${CMAKE_CURRENT_SOURCE_DIR}/decomp/orig/GPOE8P")
add_test(NAME preburst_ninja_objects_disc COMMAND preburst_game_test ninja_objects_disc
         "${CMAKE_CURRENT_SOURCE_DIR}/decomp/orig/GPOE8P")
add_test(NAME preburst_scene_files COMMAND preburst_game_test scene_files
         "${CMAKE_CURRENT_SOURCE_DIR}/decomp/orig/GPOE8P")
add_test(NAME preburst_set_rows COMMAND preburst_game_test set_rows "${CMAKE_CURRENT_SOURCE_DIR}/decomp/orig/GPOE8P")
add_test(NAME preburst_area_scripts COMMAND preburst_game_test area_scripts
         "${CMAKE_CURRENT_SOURCE_DIR}/decomp/orig/GPOE8P")
add_test(NAME preburst_motion_files COMMAND preburst_game_test motion_files
         "${CMAKE_CURRENT_SOURCE_DIR}/decomp/orig/GPOE8P")
add_test(NAME preburst_item_files COMMAND preburst_game_test item_files "${CMAKE_CURRENT_SOURCE_DIR}/decomp/orig/GPOE8P")
add_test(NAME preburst_counter_files COMMAND preburst_game_test counter_files
         "${CMAKE_CURRENT_SOURCE_DIR}/decomp/orig/GPOE8P")
add_test(NAME preburst_table_files COMMAND preburst_game_test table_files
         "${CMAKE_CURRENT_SOURCE_DIR}/decomp/orig/GPOE8P")
add_test(NAME preburst_word_files COMMAND preburst_game_test word_files "${CMAKE_CURRENT_SOURCE_DIR}/decomp/orig/GPOE8P")
# The integrity check on a disc the test writes, then on the package the boot runs, whose part is skipped without it.
add_test(NAME preburst_integrity COMMAND preburst_game_test integrity "${PREBURST_PACKAGE}")
# A block of the package's Effect_nt.rel loaded, relocated and freed on the game's heap leaves nothing bound.
add_test(NAME preburst_bind_unbind COMMAND preburst_game_test bind_unbind "${PREBURST_PACKAGE}")
# The trees of a block of the package's file, bound and drawn through the chunk draws' seam, draw the same frames with
# the block's bodies poisoned after the bind.
add_test(NAME preburst_bind_reads_nothing COMMAND preburst_game_test bind_reads_nothing "${PREBURST_PACKAGE}")
set_tests_properties(preburst_bind_unbind preburst_bind_reads_nothing PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 120)
set_tests_properties(preburst_adx_disc preburst_prs_disc preburst_ninja_bml_disc preburst_ninja_shapes_disc
                     preburst_ninja_afs_disc preburst_ninja_parts_disc preburst_ninja_objects_disc
                     preburst_scene_files preburst_set_rows preburst_area_scripts preburst_motion_files
                     preburst_item_files preburst_counter_files preburst_table_files preburst_word_files
                     PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 300)
# The game's math through the SDK's <libc/math.h>, as the game's code calls it.
add_executable(preburst_math tests/math_test.cpp)
preburst_port_includes(preburst_math)
target_link_libraries(preburst_math PRIVATE preburst_msl sonar::legacy)
add_test(NAME preburst_math COMMAND preburst_math)
# The Dolphin SDK on sonarlib's glue. The decompilation's SDK headers in one C unit with the glue's layout_check.h,
# compiled by the test, so a layout that differs fails it.
add_library(preburst_sdk_layout OBJECT EXCLUDE_FROM_ALL tests/sdk_layout.c)
preburst_port_includes(preburst_sdk_layout)
target_link_libraries(preburst_sdk_layout PRIVATE sonar::legacy sonar::kit_dolphin_sdk)
add_test(NAME preburst_sdk_layout COMMAND "${CMAKE_COMMAND}" --build "${CMAKE_BINARY_DIR}" --target preburst_sdk_layout)
# The SDK's functions the game calls, through the decompilation's headers, linked against the glue and run.
add_executable(preburst_sdk_calls tests/sdk_calls.cpp)
preburst_port_includes(preburst_sdk_calls)
target_compile_definitions(preburst_sdk_calls PRIVATE
                           PREBURST_SDK_CALLS_DIR="${CMAKE_CURRENT_BINARY_DIR}/tmp/preburst_sdk_calls")
target_link_libraries(preburst_sdk_calls PRIVATE sonar::legacy sonar::kit_dolphin_sdk)
add_test(NAME preburst_sdk_calls COMMAND preburst_sdk_calls)
# Each SDK function the game calls that the glue does not define, by the [sdk] table in port.toml: none.
add_test(NAME preburst_sdk_census COMMAND "${Python3_EXECUTABLE}" "${PREBURST_SL_PORT}" --port
         "${CMAKE_CURRENT_SOURCE_DIR}" sdk --nm "${PREBURST_NM}"
         "$<TARGET_FILE:sonar_kit_dolphin_sdk>")
# MusyX ABI structs on sonarlib's kits/gc/newsyx (sonarlib's Kits and formats guide, "NewSyX"). The decompilation's
# public MusyX headers checked against the kit's layout_check.h, so a layout that differs fails it.
add_library(preburst_musyx_layout OBJECT EXCLUDE_FROM_ALL tests/musyx_layout.cpp)
preburst_port_includes(preburst_musyx_layout)
target_link_libraries(preburst_musyx_layout PRIVATE sonar::legacy sonar::kit_newsyx)
add_test(NAME preburst_musyx_layout COMMAND "${CMAKE_COMMAND}" --build "${CMAKE_BINARY_DIR}" --target
         preburst_musyx_layout)
# The network on sonarlib's kits/gc/avetcp (sonarlib's Kits and formats guide, "AVE-TCP"). The decompilation's network
# headers in one unit, compiled as the game's sockets are, as C++, with the kit's layout_check.h, so a layout that
# differs fails it.
add_library(preburst_avetcp_layout OBJECT EXCLUDE_FROM_ALL tests/avetcp_layout.cpp)
preburst_port_includes(preburst_avetcp_layout)
target_link_libraries(preburst_avetcp_layout PRIVATE sonar::legacy sonar::kit_avetcp)
add_test(NAME preburst_avetcp_layout COMMAND "${CMAKE_COMMAND}" --build "${CMAKE_BINARY_DIR}" --target
         preburst_avetcp_layout)
# The layout tests build in the build's own tree, which takes one build at a time, and the sl_port tests above write in
# its sl_port folder in place: each takes the tree's lock (sonarlib's sonar_port_tree_lock), as the declarations' and
# the puns' tests do, so a parallel ctest runs them one at a time.
sonar_port_tree_lock(preburst_sdk_layout preburst_musyx_layout preburst_avetcp_layout preburst_headers preburst_host64
                     preburst_rewrite_faults)
# The game's own network calls on the kit, on the loopback: its sockets, its set-up and its packets' cipher, compiled as
# the game's units are, with the port's overrides, and the units under them, its task tree, its heaps and its allocator;
# tests/net_rest_of_game.cpp stands in for the rest of the game they call, the models' and the screen's seams among it.
set(PREBURST_NET_UNITS psov3/pso/network/TTcpSocket psov3/pso/network/TUdpSocket psov3/pso/network/NetworkConnect
    psov3/pso/network/PSOV3EncryptionTCP psov3/pso/network/PSOV3Encryption psov3/pso/system/task/TObject
    psov3/pso/system/THeap psov3/memory psov3/MemoryMove)
add_library(preburst_net_units OBJECT)
sonar_decomp_add_units(preburst_net_units PREFIX PREBURST ROOT "${PREBURST_DECOMP_ROOT}" UNITS ${PREBURST_NET_UNITS})
preburst_port_includes(preburst_net_units "${CMAKE_CURRENT_SOURCE_DIR}/seam")
target_link_libraries(preburst_net_units PRIVATE sonar::legacy sonar::kit_dolphin_sdk sonar::kit_avetcp)
add_executable(preburst_net tests/net_calls.cpp tests/net_rest_of_game.cpp seam/msl_ctype.c seam/pool_marks.c)
preburst_port_includes(preburst_net)
target_link_libraries(preburst_net PRIVATE preburst_net_units sonar::legacy sonar::kit_dolphin_sdk sonar::kit_avetcp)
add_test(NAME preburst_net COMMAND preburst_net)
# A host with no IPv4 address of its own has no network for the kit; the test says so and is skipped.
set_tests_properties(preburst_net PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 60)
# Online play's store without the game or a server (tests/online_store.cpp): port.online.server's choice from
# servers.toml or host[:port], each entry's Hunter's License made, kept private and given again, a fixed one read, the
# character's own left to the game, nothing given with no server chosen, no license's value in the log, and the game's
# server list: the servers listed, and an address added to servers.toml.
add_executable(preburst_online_store tests/online_store.cpp)
target_include_directories(preburst_online_store PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/seam")
target_compile_definitions(preburst_online_store
                           PRIVATE PREBURST_ONLINE_STORE_DIR="${CMAKE_CURRENT_BINARY_DIR}/tmp/preburst_online_store")
target_link_libraries(preburst_online_store PRIVATE preburst_online sonar::core)
add_test(NAME preburst_online_store COMMAND preburst_online_store)
set_tests_properties(preburst_online_store PROPERTIES TIMEOUT 60)
add_executable(preburst_online_ui tests/online_ui_test.cpp seam/online_ui.cpp)
target_include_directories(preburst_online_ui PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/seam")
target_compile_definitions(preburst_online_ui
                           PRIVATE PREBURST_ONLINE_UI_TEST_DIR="${CMAKE_CURRENT_BINARY_DIR}/tmp/preburst_online_ui")
target_link_libraries(preburst_online_ui PRIVATE preburst_online sonar::core)
add_test(NAME preburst_online_ui COMMAND preburst_online_ui)
set_tests_properties(preburst_online_ui PROPERTIES TIMEOUT 60)
# Online play end to end on a server of the test's own (tests/online_test.py): newserv on 127.0.0.1, its config written
# from its checkout's example with every listener on 127.0.0.1 alone, and preburst_port --headless --network from the
# boot into its lobby with tests/online_input.txt's presses and a Hunter's License the port makes. Registered only when
# PREBURST_NEWSERV names a newserv executable at configure time, as the option or in the environment: without one there
# is no such test, since no other server is ever reached. PREBURST_NEWSERV_SYSTEM is newserv's system folder, by
# default the one beside the executable, where newserv's own build leaves it.
set(PREBURST_NEWSERV "" CACHE FILEPATH "A newserv executable for preburst_online's server on 127.0.0.1 (empty: none)")
set(PREBURST_NEWSERV_SYSTEM "" CACHE PATH "newserv's system folder (empty: the one beside PREBURST_NEWSERV)")
set(preburst_newserv "${PREBURST_NEWSERV}")
if(preburst_newserv STREQUAL "" AND DEFINED ENV{PREBURST_NEWSERV})
    set(preburst_newserv "$ENV{PREBURST_NEWSERV}")
endif()
set(preburst_newserv_system "${PREBURST_NEWSERV_SYSTEM}")
if(preburst_newserv_system STREQUAL "" AND DEFINED ENV{PREBURST_NEWSERV_SYSTEM})
    set(preburst_newserv_system "$ENV{PREBURST_NEWSERV_SYSTEM}")
endif()
if(NOT preburst_newserv STREQUAL "")
    if(preburst_newserv_system STREQUAL "")
        cmake_path(GET preburst_newserv PARENT_PATH preburst_newserv_system)
        cmake_path(APPEND preburst_newserv_system "system")
    endif()
    if(NOT EXISTS "${preburst_newserv}" OR NOT EXISTS "${preburst_newserv_system}/config.example.json")
        message(FATAL_ERROR "PREBURST_NEWSERV: no newserv at ${preburst_newserv}, or no config.example.json in its "
                            "system folder ${preburst_newserv_system} (PREBURST_NEWSERV_SYSTEM names another)")
    endif()
    add_test(NAME preburst_online
             COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/online_test.py"
                     --port $<TARGET_FILE:preburst_port> --package "${PREBURST_PACKAGE}"
                     --script "${CMAKE_CURRENT_SOURCE_DIR}/tests/online_input.txt" --ticks 10200
                     --newserv "${preburst_newserv}" --system "${preburst_newserv_system}"
                     --work "${CMAKE_CURRENT_BINARY_DIR}/tmp/preburst_online")
    set_tests_properties(preburst_online PROPERTIES SKIP_REGULAR_EXPRESSION "preburst_online: skipped, " TIMEOUT 3300)
    add_test(NAME preburst_online_split
             COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/online_split_test.py"
                     --port $<TARGET_FILE:preburst_port> --package "${PREBURST_PACKAGE}"
                     --newserv "${preburst_newserv}" --system "${preburst_newserv_system}"
                     --work "${CMAKE_CURRENT_BINARY_DIR}/tmp/preburst_online_split")
    set_tests_properties(preburst_online_split PROPERTIES
                         SKIP_REGULAR_EXPRESSION "preburst_online_split: skipped, " TIMEOUT 3300)
endif()
# MusyX calls directly on sonarlib's kits/gc/newsyx: PSO's start, PCM16/ADPCM streams, and long-delay Aux A round-trip.
add_executable(preburst_musyx tests/musyx_calls.cpp)
preburst_port_includes(preburst_musyx)
target_link_libraries(preburst_musyx PRIVATE sonar::legacy sonar::kit_dolphin_sdk sonar::kit_newsyx)
add_test(NAME preburst_musyx COMMAND preburst_musyx)
# Each function and datum in a section of its own, and the sections nothing calls dropped at the link, by the host's
# linker: link or lld-link on Windows (MinGW's aside), ld64 on macOS, or else GNU's and LLD's. COFF linkers resolve
# symbols across loaded objects before /OPT:REF (--gc-sections) discards unreferenced sections, so dead-section links
# also pass /FORCE:UNRESOLVED (or MinGW ld.lld's --Xlink=/force:unresolved).
include(CheckLinkerFlag)
set(PREBURST_OWN_SECTIONS -ffunction-sections -fdata-sections)
if(WIN32 AND NOT MINGW)
    set(PREBURST_DROP_SECTIONS LINKER:/OPT:REF LINKER:/FORCE:UNRESOLVED)
elseif(WIN32 AND MINGW)
    set(PREBURST_DROP_SECTIONS LINKER:--gc-sections)
    check_linker_flag(CXX "LINKER:--Xlink=/force:unresolved" _preburst_has_xlink_force)
    if(_preburst_has_xlink_force)
        list(APPEND PREBURST_DROP_SECTIONS "LINKER:--Xlink=/force:unresolved")
    endif()
elseif(APPLE)
    set(PREBURST_DROP_SECTIONS LINKER:-dead_strip)
else()
    set(PREBURST_DROP_SECTIONS LINKER:--gc-sections)
endif()
# The C fallbacks of the game's assembly: the 14 units that hold it, compiled again with each function and datum in a
# section of its own, which preburst_game cannot give without building all of it, linked with the unused sections
# dropped, and each fallback called. Their overrides include the seams' header, whose functions only dropped sections
# call.
set(PREBURST_ASM_UNITS psov3/MotionContext psov3/MatrixTransforms psov3/MatrixVector
    psov3/GinjaDrawUtil psov3/ntUtl psov3/SinCosTable psov3/DebugFont
    psov3/MatrixTranslate psov3/MatrixStack psov3/ChunkModelDraw
    psov3/SceneFog psov3/LaunchDol)
add_library(preburst_asm_units OBJECT)
sonar_decomp_add_units(preburst_asm_units PREFIX PREBURST ROOT "${PREBURST_DECOMP_ROOT}" UNITS ${PREBURST_ASM_UNITS})
preburst_port_includes(preburst_asm_units "${CMAKE_CURRENT_SOURCE_DIR}/seam")
target_link_libraries(preburst_asm_units PRIVATE sonar::legacy sonar::kit_dolphin_sdk)
target_compile_definitions(preburst_asm_units PRIVATE main=preburst_game_main)
target_compile_options(preburst_asm_units PRIVATE ${PREBURST_OWN_SECTIONS})
add_executable(preburst_asm tests/asm/main.cpp tests/asm/data.cpp tests/asm/matrix_stack.cpp
               tests/asm/matrix_node.cpp tests/asm/chunk.cpp)
preburst_port_includes(preburst_asm)
target_link_libraries(preburst_asm PRIVATE preburst_asm_units sonar::legacy sonar::kit_dolphin_sdk)
target_link_options(preburst_asm PRIVATE ${PREBURST_DROP_SECTIONS})
add_test(NAME preburst_asm COMMAND preburst_asm)

# preburst-import, the port's importer (importer/; docs/architecture.md, The importer): the player's disc into the
# package the game reads, through sonar::import, in a library the tests link too. The release it reads,
# importer/disc.txt, and the members of its archives the importer converts one by one, importer/members.txt, are in
# the program as text.
file(READ "${CMAKE_CURRENT_SOURCE_DIR}/importer/disc.txt" preburst_release_text)
file(READ "${CMAKE_CURRENT_SOURCE_DIR}/importer/members.txt" preburst_members_text)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/importer/disc.txt"
                                                               "${CMAKE_CURRENT_SOURCE_DIR}/importer/members.txt")
file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/importer/release_text.cpp"
     CONTENT
         "// Written by CMakeLists.txt from importer/disc.txt and importer/members.txt.\nnamespace preburst_import {\nextern const char release_text[];\nconst char release_text[] = R\"preburst(@preburst_release_text@)preburst\";\nextern const char members_text[];\nconst char members_text[] = R\"preburst(@preburst_members_text@)preburst\";\n} // namespace preburst_import\n"
     @ONLY)
add_library(preburst_import_lib STATIC importer/rules.cpp importer/converters.cpp importer/release.cpp
            importer/cipher.cpp
            importer/relocs.cpp importer/table.cpp importer/walk.cpp importer/ninja.cpp importer/bml.cpp
            importer/afs.cpp importer/gsl.cpp importer/rlc.cpp importer/integrity.cpp importer/import.cpp
            importer/models.cpp
            "${CMAKE_CURRENT_BINARY_DIR}/importer/release_text.cpp")
target_include_directories(preburst_import_lib PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/importer")
preburst_port_includes(preburst_import_lib)
target_compile_features(preburst_import_lib PUBLIC cxx_std_20)
target_link_libraries(preburst_import_lib PUBLIC sonar::import sonar::fmt_prs sonar::fmt_afs sonar::kit_ninja
                      sonar::core preburst_model_store)
# The console layouts of the structures it converts, against the game's own types, which the decompilation's headers
# declare, and the roots the game reads as untyped pointers (importer/walk_roots.h). CsnGeometry.h's <dolphin/mtx.h>
# brings the port's <libc/math.h>, whose inline math spells CodeWarrior's intrinsics, so sonar/legacy/compiler.h, which
# the game's units are given by sonar::legacy, comes first.
sonar_add_schema(preburst_import_lib importer/preburst.schema PREFIX preburst LANGUAGE CXX
                 INCLUDES sonar/legacy/compiler.h pso/effect/particle/ParticleParam.h pso/boss/derolle/TObjBoss2Tunnel.h
                          pso/system/BmlResource.h pso/player/PlayerLevelTable.h pso/ui/frontend/TAdDrawLineCtrl.h
                          pso/ui/frontend/TAdDrawLineTask.h pso/system/NinjaTypes.h ginja/GinjaMaterialState.h
                          ginja/GinjaModel.h pso/system/scene/TSceneMaterial.h pso/system/scene/TScene.h
                          pso/map/CsnGeometry.h pso/map/MapSetArchive.h pso/item/item_pmt.h pso/item/TItemData.h
                          pso/item/TItemObject.h pso/item/armor/TItemProUnit.h pso/weapon/WeaponAttackActions.h
                          pso/technique/TechniqueBoost.h pso/item/mag/TItemMag.h pso/item/mag/TItemMagSub.h
                          pso/item/drop/TItemDrop.h pso/render/TFogCtrl.h pso/effect/TEffIndirectCtrl.h
                          pso/object/switch/TOChatSensor.h pso/ui/window/TWindowDD.h walk_roots.h)
add_executable(preburst-import importer/main.cpp)
target_link_libraries(preburst-import PRIVATE preburst_import_lib)
if(WIN32 AND _preburst_rc)
    add_dependencies(preburst-import preburst_icons)
    target_include_directories(preburst-import PRIVATE "${preburst_generated}")
    target_sources(preburst-import PRIVATE "${preburst_generated}/preburst.rc")
endif()
# The importer's tests (tests/import_test.cpp), with the game's own cipher and integrity check, the two units compiled
# as the game's are, each function in a section of its own, and linked with those the tests do not call dropped. The
# integrity check is the game's lines, as the console ran them on the disc's files: OpeningMovie from the decomp's
# source, without the port's override of the check (override/verify_game_file_integrity.cpp), which reads the record.
set(PREBURST_IMPORT_UNITS psov3/pso/system/SubtractiveRng psov3/pso/ui/frontend/OpeningMovie)
add_library(preburst_import_units OBJECT)
block(SCOPE_FOR VARIABLES)
    unset(PREBURST_UNIT_psov3/pso/ui/frontend/OpeningMovie_OVERLAY)
    sonar_decomp_add_units(preburst_import_units PREFIX PREBURST ROOT "${PREBURST_DECOMP_ROOT}" UNITS
                           ${PREBURST_IMPORT_UNITS})
endblock()
preburst_port_includes(preburst_import_units)
target_link_libraries(preburst_import_units PRIVATE sonar::legacy sonar::kit_dolphin_sdk)
target_compile_definitions(preburst_import_units PRIVATE main=preburst_game_main)
target_compile_options(preburst_import_units PRIVATE ${PREBURST_OWN_SECTIONS})
add_executable(preburst_import_test tests/import_test.cpp tests/import_game.cpp)
preburst_port_includes(preburst_import_test)
target_link_libraries(preburst_import_test PRIVATE preburst_import_lib preburst_import_units sonar::legacy
                      sonar::kit_dolphin_sdk)
target_link_options(preburst_import_test PRIVATE ${PREBURST_DROP_SECTIONS})
# Rule matching, each converter and layer on inputs built by the test, and the import's refusals on discs it builds.
add_test(NAME preburst_import_units COMMAND preburst_import_test units
         "${CMAKE_CURRENT_BINARY_DIR}/tmp/preburst_import_units")
# Every file of the release decided by a row and every row deciding one, and the integrity list the game's table.
add_test(NAME preburst_import_rules COMMAND preburst_import_test rules)
# The importer's cipher against the game's SubtractiveRng.
add_test(NAME preburst_import_cipher COMMAND preburst_import_test cipher)
# The player's disc imported twice into packages in the build's tree, and the packages read back; skipped (77) when
# decomp/orig/GPOE8P holds no image.
add_test(NAME preburst_import_disc COMMAND preburst_import_test disc "${CMAKE_CURRENT_SOURCE_DIR}/decomp/orig/GPOE8P"
         "${CMAKE_CURRENT_BINARY_DIR}/tmp/preburst_import_disc")
set_tests_properties(preburst_import_disc PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 900)
# The disc's Ninja and Ginja models, relocated as the game's loaders relocate them, the .rel files by the importer's
# reader, compiled by sonarlib's Ninja kit, with what each compile leaves out printed (tests/ninja_disc.cpp); skipped
# (77) when decomp/orig/GPOE8P holds no image.
add_executable(preburst_ninja_disc tests/ninja_disc.cpp tests/disc_image.cpp)
target_link_libraries(preburst_ninja_disc PRIVATE preburst_import_lib sonar::kit_ninja sonar::fmt_disc)
add_test(NAME preburst_ninja_disc COMMAND preburst_ninja_disc "${CMAKE_CURRENT_SOURCE_DIR}/decomp/orig/GPOE8P")
set_tests_properties(preburst_ninja_disc PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 300)
# The import's compile pass on the disc (importer/models.cpp, tests/models_test.cpp): every tree and model of the files
# the model converters convert compiled with no failure, and bad parameters or unset vertex state only where named; each
# file's store written and read back, its models with their keys and counts; each stored offset an element whose
# host bytes are its console bytes converted; the units by their files' classes (importer/rules.cpp), no unit held by
# files of two; and the chunk models of every eighth file and of the files skin_files names, at rest and in random
# poses, skinned as the console sums them (skin-short; `preburst_models_test skin` sweeps every file). Skipped (77)
# when decomp/orig/GPOE8P holds no image.
add_executable(preburst_models_test tests/models_test.cpp tests/disc_image.cpp)
target_link_libraries(preburst_models_test PRIVATE preburst_import_lib sonar::kit_ninja sonar::fmt_disc)
foreach(mode IN ITEMS compiles roundtrip offsets classes skin-short)
    if(mode STREQUAL "compiles")
        set(name preburst_import_compiles_models)
    elseif(mode STREQUAL "roundtrip")
        set(name preburst_model_store_roundtrip)
    elseif(mode STREQUAL "classes")
        set(name preburst_model_classes)
    elseif(mode STREQUAL "skin-short")
        set(name preburst_models_skin)
    else()
        set(name preburst_import_offsets)
    endif()
    add_test(NAME ${name} COMMAND preburst_models_test ${mode} "${CMAKE_CURRENT_SOURCE_DIR}/decomp/orig/GPOE8P")
    set_tests_properties(${name} PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 900)
endforeach()
add_test(NAME preburst_import_help COMMAND preburst-import --help)
set_tests_properties(preburst_import_help PROPERTIES PASS_REGULAR_EXPRESSION "^usage: preburst-import")
# Every member of the schema's structures named, against the game's types in the test's debug information.
sonar_add_schema_check(preburst_import_schema importer/preburst.schema TARGET preburst_import_test)

option(PREBURST_INSTALL "Install pre:burst binaries and desktop integration assets" ON)
if(PREBURST_INSTALL)
    include(GNUInstallDirs)
    install(TARGETS preburst_port preburst-import RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}")
    if(UNIX AND NOT APPLE)
        install(FILES "${CMAKE_CURRENT_SOURCE_DIR}/packaging/linux/io.github.teamosp.reburst.desktop"
                DESTINATION "${CMAKE_INSTALL_DATADIR}/applications")
        install(FILES "${CMAKE_CURRENT_SOURCE_DIR}/packaging/linux/io.github.teamosp.reburst.metainfo.xml"
                DESTINATION "${CMAKE_INSTALL_DATADIR}/metainfo")
        install(DIRECTORY "${preburst_generated}/icons/hicolor"
                DESTINATION "${CMAKE_INSTALL_DATADIR}/icons")
    endif()
endif()
endif()
