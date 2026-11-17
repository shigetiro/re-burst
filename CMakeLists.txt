# Phantasy Star Online's port: the units of its decompilation, a submodule it never edits, with the port's own edits
# (sonarlib's docs/steps/m7-1c.md). Nothing links sonarlib before the first units compile.
cmake_minimum_required(VERSION 3.25)
project(pso_sonarlib LANGUAGES C CXX)

set(SONARLIB_DIR "${CMAKE_CURRENT_SOURCE_DIR}/sonarlib" CACHE PATH "sonarlib's source tree")
include("${SONARLIB_DIR}/cmake/SonarPort.cmake")

sonar_port_read(PREFIX PSO PORT "${CMAKE_CURRENT_SOURCE_DIR}")

enable_testing()
find_package(Python3 3.11 COMPONENTS Interpreter REQUIRED)
set(PSO_SL_PORT "${SONARLIB_DIR}/tools/port/sl_port.py")
# The decompilation at the lock's commit and untouched, and each edit against the lock.
add_test(NAME pso_check COMMAND "${Python3_EXECUTABLE}" "${PSO_SL_PORT}" --port "${CMAKE_CURRENT_SOURCE_DIR}" check)
# The readiness counts and the units with no source.
add_test(NAME pso_status COMMAND "${Python3_EXECUTABLE}" "${PSO_SL_PORT}" --port "${CMAKE_CURRENT_SOURCE_DIR}" status)
