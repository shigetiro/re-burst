# The port's version, for its logs, its crash reports and a recording's header: writes OUT, a header that defines
# PREBURST_VERSION as the checkout's commit, 12 hex digits, with "+" after it when the tree has changes that are not
# committed (`git describe --always --dirty=+`), or as "unknown" where SOURCE is not a git checkout or git is missing:
#   cmake -DSOURCE=<the port's directory> -DOUT=<preburst_version.h> -P version.cmake
# It runs at each build (CMakeLists.txt, preburst_version) and writes the file only when its text changes, so a build
# of the same commit compiles nothing again.
cmake_minimum_required(VERSION 3.25)

foreach(variable IN ITEMS SOURCE OUT)
    if("${${variable}}" STREQUAL "")
        message(FATAL_ERROR "version.cmake: ${variable} is not set")
    endif()
endforeach()

set(version unknown)
find_program(git git)
if(git)
    execute_process(COMMAND "${git}" -C "${SOURCE}" describe --always --dirty=+ --abbrev=12 --exclude=*
                    RESULT_VARIABLE result OUTPUT_VARIABLE described ERROR_QUIET OUTPUT_STRIP_TRAILING_WHITESPACE)
    if(result EQUAL 0 AND described MATCHES "^[0-9a-f]+\\+?$")
        set(version "${described}")
    endif()
endif()

set(text "// Written by cmake/version.cmake at each build: the port's commit, with \"+\" for changes not committed.\n")
string(APPEND text "#define PREBURST_VERSION \"${version}\"\n")
set(old "")
if(EXISTS "${OUT}")
    file(READ "${OUT}" old)
endif()
if(NOT old STREQUAL text)
    file(WRITE "${OUT}" "${text}")
endif()
