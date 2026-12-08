# SPDX-License-Identifier: GPL-3.0-or-later
# Optional Sega Dreamcast (KallistiOS + GLdc) toolchain wrapper for pre:burst.
#
# Usage:
#   source /opt/toolchains/dc/kos/environ.sh
#   SONARLIB_DIR=/path/to/sonarlib cmake --preset dreamcast-kos
#   cmake --build --preset dreamcast-kos --target preburst_port

if(DEFINED ENV{KOS_BASE} AND EXISTS "$ENV{KOS_BASE}/utils/cmake/kallistios.cmake")
    include("$ENV{KOS_BASE}/utils/cmake/kallistios.cmake")
elseif(EXISTS "/opt/toolchains/dc/kos/utils/cmake/kallistios.cmake")
    set(ENV{KOS_BASE} "/opt/toolchains/dc/kos")
    include("/opt/toolchains/dc/kos/utils/cmake/kallistios.cmake")
else()
    message(FATAL_ERROR
        "pre:burst dreamcast-kos toolchain: KallistiOS not found.\n"
        "Install KallistiOS + kos-ports (GLdc, freetype) and source environ.sh so KOS_BASE is set,\n"
        "or install to /opt/toolchains/dc/kos.")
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
set(SONAR_WITH_UI ON CACHE BOOL "" FORCE)
set(SONAR_UI_COMPACT_FONTS ON CACHE BOOL "" FORCE)
set(SONAR_BUILD_TOOLS OFF CACHE BOOL "" FORCE)
set(SONAR_BUILD_TESTS OFF CACHE BOOL "" FORCE)
