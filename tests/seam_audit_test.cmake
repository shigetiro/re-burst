# Runs the seam audit over the translation units the build compiles (docs/architecture.md, No GX):
#   cmake -DSL_SEAM_AUDIT=<sl-seam-audit> -DPOLICY=<seam-policy.toml> -DCOMMANDS=<compile_commands.json> -DROOT=<root>
#         -DTREE=<the build's sl_port/tree> -DOUT=<folder> -P seam_audit_test.cmake
# The game's units compile from the build's tree, which the policy names under build/sl_port/tree/, the default build's;
# for another build folder under the root, the policy is copied into OUT with the tree's path in its place. It must exit
# 0, every file that names GX listed, no types file calling and no entry stale, and print the line below, with no file
# transitional, so a file that starts or stops naming GX changes this test with the policy. The line's last count,
# skipped, is left out: it counts the units outside the root (sonarlib's own, which its pin changes) and the includes
# that resolve nowhere. No disc.
cmake_minimum_required(VERSION 3.25)

foreach(variable IN ITEMS SL_SEAM_AUDIT POLICY COMMANDS ROOT TREE OUT)
    if("${${variable}}" STREQUAL "")
        message(FATAL_ERROR "preburst_seam_audit: ${variable} is not set")
    endif()
endforeach()

file(RELATIVE_PATH tree "${ROOT}" "${TREE}")
if(tree MATCHES "^\\.\\./" OR IS_ABSOLUTE "${tree}")
    message(FATAL_ERROR "preburst_seam_audit: the build's tree ${TREE} is not under the root ${ROOT}")
endif()
set(policy "${POLICY}")
if(NOT tree STREQUAL "build/sl_port/tree")
    file(READ "${POLICY}" text)
    string(REPLACE "\"build/sl_port/tree/" "\"${tree}/" text "${text}")
    set(policy "${OUT}/seam-policy.toml")
    file(WRITE "${policy}" "${text}")
endif()

set(expected "seam GX transitional 0 calls 0 list 0 reference 10 types 78 unsupported 0 sdk 0 glue 0 unlisted 0")
string(APPEND expected " called 0 stale 0")
execute_process(COMMAND "${SL_SEAM_AUDIT}" --policy "${policy}" --commands "${COMMANDS}" --root "${ROOT}"
                RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE errors)
message("exit ${result}:\n${output}${errors}")
if(NOT result EQUAL 0)
    message(FATAL_ERROR "preburst_seam_audit: the audit failed (${result})")
endif()
string(REGEX MATCH "seam GX [^\n]* stale [0-9]+" line "${output}")
if(NOT line STREQUAL expected)
    message(FATAL_ERROR "preburst_seam_audit: the audit's line is not the test's:\n${line}\nexpected:\n${expected}")
endif()
