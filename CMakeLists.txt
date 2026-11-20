# Project OSP: Phantasy Star Online Episode I & II Plus built natively from the pso-decomp decompilation on
# sonarlib (README.md; docs/architecture.md). The decompilation is the submodule decomp/, never edited; sonarlib is
# fetched at the commit pinned below, or taken from a checkout given as SONARLIB_DIR.
cmake_minimum_required(VERSION 3.28)
project(osp LANGUAGES C CXX)

set(SONARLIB_DIR "" CACHE PATH "A sonarlib checkout to build against instead of the pinned commit (empty: fetch it)")
set(FETCHCONTENT_SOURCE_DIR_SONARLIB "${SONARLIB_DIR}" CACHE PATH "" FORCE)

include(FetchContent)
# sonarlib's pinned commit; from sonarlib 1.0 a release tag, and an installed sonarlib 1.x is used first.
FetchContent_Declare(sonarlib
    GIT_REPOSITORY git@github.com:zeroz41/sonarlib.git
    GIT_TAG 2ad23f27ae6e3bd1130ccc6e3b346b45850168b0
    EXCLUDE_FROM_ALL)
FetchContent_MakeAvailable(sonarlib)
# Where it came from, for the osp script's commands that run sl_port.
file(REAL_PATH "${sonarlib_SOURCE_DIR}" OSP_SONARLIB_DIR)
file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/sonarlib-dir" "${OSP_SONARLIB_DIR}")

include("${sonarlib_SOURCE_DIR}/cmake/SonarPort.cmake")
sonar_port_read(PREFIX OSP PORT "${CMAKE_CURRENT_SOURCE_DIR}")

# The game's units, left out of the default build until they compile (sonarlib's docs/roadmap.md, Project OSP),
# with CodeWarrior's spellings and the exact-sim flags from sonar::legacy.
add_library(osp_game OBJECT EXCLUDE_FROM_ALL)
sonar_decomp_add_units(osp_game PREFIX OSP ROOT "${OSP_DECOMP_ROOT}" UNITS ${OSP_PORT_UNITS})
target_include_directories(osp_game PRIVATE ${OSP_PORT_INCLUDE_DIRS})
target_link_libraries(osp_game PRIVATE sonar::legacy)

enable_testing()
find_package(Python3 3.11 COMPONENTS Interpreter REQUIRED)
set(OSP_SL_PORT "${sonarlib_SOURCE_DIR}/tools/port/sl_port.py")
add_test(NAME osp_check COMMAND "${Python3_EXECUTABLE}" "${OSP_SL_PORT}" --port "${CMAKE_CURRENT_SOURCE_DIR}" check)
add_test(NAME osp_status COMMAND "${Python3_EXECUTABLE}" "${OSP_SL_PORT}" --port "${CMAKE_CURRENT_SOURCE_DIR}" status)
# Each of osp_game's units preprocesses with its build command and reaches none of the decompilation's stand-ins
# for the host's headers.
add_test(NAME osp_headers COMMAND "${Python3_EXECUTABLE}" "${OSP_SL_PORT}" --port "${CMAKE_CURRENT_SOURCE_DIR}" headers
         --out "${CMAKE_CURRENT_BINARY_DIR}/sl_port" "${CMAKE_CURRENT_BINARY_DIR}/compile_commands.json")
