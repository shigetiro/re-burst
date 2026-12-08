# SPDX-License-Identifier: GPL-3.0-or-later
# Optional Sega Dreamcast (KallistiOS + GLdc) toolchain wrapper for pre:burst.
#
# Usage:
#   source /opt/toolchains/dc/kos/environ.sh
#   cmake --preset dreamcast-kos -DSONARLIB_DIR=/path/to/sonarlib
#   cmake --build --preset dreamcast-kos --target preburst_port

if(DEFINED ENV{KOS_CMAKE_TOOLCHAIN} AND EXISTS "$ENV{KOS_CMAKE_TOOLCHAIN}")
    include("$ENV{KOS_CMAKE_TOOLCHAIN}")
elseif(DEFINED ENV{KOS_BASE} AND EXISTS "$ENV{KOS_BASE}/utils/cmake/dreamcast.toolchain.cmake")
    include("$ENV{KOS_BASE}/utils/cmake/dreamcast.toolchain.cmake")
elseif(EXISTS "/opt/toolchains/dc/kos/utils/cmake/dreamcast.toolchain.cmake")
    set(ENV{KOS_BASE} "/opt/toolchains/dc/kos")
    include("/opt/toolchains/dc/kos/utils/cmake/dreamcast.toolchain.cmake")
elseif(DEFINED ENV{KOS_BASE} AND EXISTS "$ENV{KOS_BASE}/utils/cmake/kallistios.cmake")
    include("$ENV{KOS_BASE}/utils/cmake/kallistios.cmake")
else()
    message(FATAL_ERROR
        "pre:burst dreamcast-kos toolchain: KallistiOS not found.\n"
        "Run inside docker.io/kallistios/dc-kos-toolchain:latest, or install KallistiOS + kos-ports\n"
        "(GLdc, freetype) and source environ.sh so KOS_BASE / KOS_CMAKE_TOOLCHAIN are set.")
endif()

set(PREBURST_DREAMCAST ON CACHE BOOL "" FORCE)
set(PREBURST_RAYS OFF CACHE BOOL "" FORCE)
set(PREBURST_HOST64 OFF CACHE BOOL "" FORCE)
set(SONAR_TARGET_CONSOLE "dreamcast" CACHE STRING "" FORCE)
set(SONAR_GPU_PROFILE "legacy" CACHE STRING "" FORCE)
set(SONAR_WITH_SDL3 OFF CACHE BOOL "" FORCE)
set(SONAR_WITH_GL OFF CACHE BOOL "" FORCE)
set(SONAR_WITH_SHADERCROSS "OFF" CACHE STRING "" FORCE)
set(SONAR_BUILD_SHADERS OFF CACHE BOOL "" FORCE)
set(SONAR_WITH_UI OFF CACHE BOOL "" FORCE)
set(SONAR_UI_COMPACT_FONTS ON CACHE BOOL "" FORCE)
set(SONAR_BUILD_TOOLS OFF CACHE BOOL "" FORCE)
set(SONAR_BUILD_TESTS OFF CACHE BOOL "" FORCE)

# Optimize Dreamcast SH-4 builds for 16 MB RAM: -Os + section GC + no unwind tables.
string(APPEND CMAKE_C_FLAGS_INIT " -Os -ffunction-sections -fdata-sections -fno-unwind-tables -fno-asynchronous-unwind-tables")
string(APPEND CMAKE_CXX_FLAGS_INIT " -Os -ffunction-sections -fdata-sections -fno-unwind-tables -fno-asynchronous-unwind-tables")
string(APPEND CMAKE_EXE_LINKER_FLAGS_INIT " -Wl,--gc-sections")
