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
    GIT_TAG c7d76352f4e96f5fa920a3cca2c421f968776fd2
    EXCLUDE_FROM_ALL)
FetchContent_MakeAvailable(sonarlib)
# Where it came from, for the osp script's commands that run sl_port.
file(REAL_PATH "${sonarlib_SOURCE_DIR}" OSP_SONARLIB_DIR)
file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/sonarlib-dir" "${OSP_SONARLIB_DIR}")

include("${sonarlib_SOURCE_DIR}/cmake/SonarPort.cmake")
sonar_port_read(PREFIX OSP PORT "${CMAKE_CURRENT_SOURCE_DIR}")

# The game's math library, MSL's math units, which the game's math calls instead of the host's under
# sonar/legacy_libm.h's names (sonarlib's docs/steps/pso-3.md). MSL's own headers come after the game's.
set(OSP_LIBM_UNITS ${OSP_PORT_UNITS})
list(FILTER OSP_LIBM_UNITS INCLUDE REGEX "^psov3/PowerPC_EABI_Support/")
add_library(osp_libm OBJECT)
sonar_decomp_add_units(osp_libm PREFIX OSP ROOT "${OSP_DECOMP_ROOT}" UNITS ${OSP_LIBM_UNITS})
target_compile_definitions(osp_libm PRIVATE SONAR_LEGACY_LIBM_UNIT)
target_include_directories(osp_libm PRIVATE ${OSP_PORT_INCLUDE_DIRS}
                           "${OSP_DECOMP_ROOT}/libs/PowerPC_EABI_Support/include")
target_link_libraries(osp_libm PRIVATE sonar::legacy)

# The game's units, left out of the default build until they compile (sonarlib's docs/roadmap.md, Project OSP),
# with CodeWarrior's spellings and the exact-sim flags from sonar::legacy.
set(OSP_GAME_UNITS ${OSP_PORT_UNITS})
list(FILTER OSP_GAME_UNITS EXCLUDE REGEX "^psov3/PowerPC_EABI_Support/")
add_library(osp_game OBJECT EXCLUDE_FROM_ALL)
sonar_decomp_add_units(osp_game PREFIX OSP ROOT "${OSP_DECOMP_ROOT}" UNITS ${OSP_GAME_UNITS})
target_include_directories(osp_game PRIVATE ${OSP_PORT_INCLUDE_DIRS})
# The Dolphin SDK's functions under their own names, from sonarlib's glue (sonarlib's docs/steps/pso-6.md).
target_link_libraries(osp_game PRIVATE sonar::legacy sonar::kit_dolphin_sdk)
# The game's main, which returns nothing and which C++ on the host would take for the program's, under a name of its
# own for the port's entry to call. Its header declares it too, so every game unit takes the name.
target_compile_definitions(osp_game PRIVATE main=osp_game_main)

enable_testing()
find_package(Python3 3.11 COMPONENTS Interpreter REQUIRED)
set(OSP_SL_PORT "${sonarlib_SOURCE_DIR}/tools/port/sl_port.py")
add_test(NAME osp_check COMMAND "${Python3_EXECUTABLE}" "${OSP_SL_PORT}" --port "${CMAKE_CURRENT_SOURCE_DIR}" check)
add_test(NAME osp_status COMMAND "${Python3_EXECUTABLE}" "${OSP_SL_PORT}" --port "${CMAKE_CURRENT_SOURCE_DIR}" status)
# Each unit the port compiles preprocesses with its build command and reaches none of the decompilation's stand-ins
# for the host's headers.
add_test(NAME osp_headers COMMAND "${Python3_EXECUTABLE}" "${OSP_SL_PORT}" --port "${CMAKE_CURRENT_SOURCE_DIR}" headers
         --out "${CMAKE_CURRENT_BINARY_DIR}/sl_port" "${CMAKE_CURRENT_BINARY_DIR}/compile_commands.json")
# No object of the game's math library calls the host's.
add_test(NAME osp_libm_check COMMAND "${Python3_EXECUTABLE}" "${OSP_SL_PORT}" --port "${CMAKE_CURRENT_SOURCE_DIR}" libm
         "$<TARGET_OBJECTS:osp_libm>" COMMAND_EXPAND_LISTS)
# The game's math through the SDK's <libc/math.h>, as the game's code calls it.
add_executable(osp_math tests/math_test.cpp)
target_include_directories(osp_math PRIVATE ${OSP_PORT_INCLUDE_DIRS})
target_link_libraries(osp_math PRIVATE osp_libm sonar::legacy)
add_test(NAME osp_math COMMAND osp_math)
# The Dolphin SDK on sonarlib's glue (sonarlib's docs/steps/pso-6.md). The decompilation's SDK headers in one C unit
# with the glue's layout_check.h, compiled by the test, so a layout that differs fails it.
add_library(osp_sdk_layout OBJECT EXCLUDE_FROM_ALL tests/sdk_layout.c)
target_include_directories(osp_sdk_layout PRIVATE ${OSP_PORT_INCLUDE_DIRS})
target_link_libraries(osp_sdk_layout PRIVATE sonar::legacy sonar::kit_dolphin_sdk)
add_test(NAME osp_sdk_layout COMMAND "${CMAKE_COMMAND}" --build "${CMAKE_BINARY_DIR}" --target osp_sdk_layout)
# The SDK's functions the game calls, through the decompilation's headers, linked against the glue and run.
add_executable(osp_sdk_calls tests/sdk_calls.cpp)
target_include_directories(osp_sdk_calls PRIVATE ${OSP_PORT_INCLUDE_DIRS})
target_compile_definitions(osp_sdk_calls PRIVATE OSP_SDK_CALLS_DIR="${CMAKE_CURRENT_BINARY_DIR}/tmp/osp_sdk_calls")
target_link_libraries(osp_sdk_calls PRIVATE sonar::legacy sonar::kit_dolphin_sdk)
add_test(NAME osp_sdk_calls COMMAND osp_sdk_calls)
# Each SDK function the game calls that the glue does not define, by the [sdk] table in port.toml: none.
add_test(NAME osp_sdk_census COMMAND "${Python3_EXECUTABLE}" "${OSP_SL_PORT}" --port "${CMAKE_CURRENT_SOURCE_DIR}" sdk
         "$<TARGET_FILE:sonar_kit_dolphin_sdk>")
