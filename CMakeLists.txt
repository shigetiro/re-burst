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
    GIT_TAG b89cae4fd6e73b585fdc08b437d389c4094471ed
    EXCLUDE_FROM_ALL)
FetchContent_MakeAvailable(sonarlib)

include("${sonarlib_SOURCE_DIR}/cmake/SonarPort.cmake")
sonar_port_read(PREFIX OSP PORT "${CMAKE_CURRENT_SOURCE_DIR}")

enable_testing()
find_package(Python3 3.11 COMPONENTS Interpreter REQUIRED)
set(OSP_SL_PORT "${sonarlib_SOURCE_DIR}/tools/port/sl_port.py")
add_test(NAME osp_check COMMAND "${Python3_EXECUTABLE}" "${OSP_SL_PORT}" --port "${CMAKE_CURRENT_SOURCE_DIR}" check)
add_test(NAME osp_status COMMAND "${Python3_EXECUTABLE}" "${OSP_SL_PORT}" --port "${CMAKE_CURRENT_SOURCE_DIR}" status)
