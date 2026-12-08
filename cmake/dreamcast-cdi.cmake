# SPDX-License-Identifier: GPL-3.0-or-later
# Packages the Dreamcast SH-4 ELF and 32-bit preburst.pkg into a self-booting CDI image via mkdcdisc.
# Stages /cd/preburst.pkg with a clean filename and validates the package header is a 32-bit little-endian SLPACK.

if(NOT EXISTS "${PACKAGE}")
    message(FATAL_ERROR
        "preburst-dreamcast-cdi: Dreamcast asset package not found at:\n"
        "  ${PACKAGE}\n"
        "Build the 32-bit packed Dreamcast package first:\n"
        "  cmake --preset dreamcast-import -DSONARLIB_DIR=../sonarlib\n"
        "  cmake --build --preset dreamcast-import\n"
        "  ./build-dreamcast-import/preburst-import decomp/orig/GPOE8P/<disc>.iso \\\n"
        "    build-dreamcast-import/preburst-raw.pkg import-cache-dc\n"
        "  ./build-dreamcast-import/_deps/sonarlib-build/tools/sl-package pack \\\n"
        "    build-dreamcast-import/preburst-raw.pkg build-dreamcast-import/preburst.pkg\n"
        "(Or pass -DPREBURST_DREAMCAST_PACKAGE=/path/to/preburst.pkg.)")
endif()

# Sanity-check the SLPACK magic and 32-bit little-endian ABI bytes (offsets 0..7 magic, 16 ptr=4, 17 long=4, 18 le=1).
file(READ "${PACKAGE}" _hdr OFFSET 0 LIMIT 20 HEX)
string(SUBSTRING "${_hdr}" 0 16 _magic)
string(SUBSTRING "${_hdr}" 32 6 _abi)
if(NOT _magic STREQUAL "534c5041434b1a0a")
    message(FATAL_ERROR "preburst-dreamcast-cdi: ${PACKAGE} is not a valid SLPACK package")
endif()
if(NOT _abi STREQUAL "040401")
    message(FATAL_ERROR
        "preburst-dreamcast-cdi: ${PACKAGE} has ABI ${_abi}, expected 32-bit little-endian (040401) for Dreamcast.\n"
        "Import it with the 32-bit 'dreamcast-import' preset instead of the 64-bit host importer.")
endif()

file(MAKE_DIRECTORY "${STAGING}")
set(_staged_pkg "${STAGING}/preburst.pkg")
file(REMOVE "${_staged_pkg}")
execute_process(COMMAND "${CMAKE_COMMAND}" -E create_symlink "${PACKAGE}" "${_staged_pkg}" RESULT_VARIABLE _sym_rc)
if(NOT _sym_rc EQUAL 0)
    file(COPY_FILE "${PACKAGE}" "${_staged_pkg}")
endif()

execute_process(
    COMMAND "${MKDCDISC}" -N -e "${ELF}" -f "${_staged_pkg}" -o "${OUTPUT}" -n "PREBURST"
    RESULT_VARIABLE _rc)
if(NOT _rc EQUAL 0)
    message(FATAL_ERROR "preburst-dreamcast-cdi: mkdcdisc failed with exit code ${_rc}")
endif()
