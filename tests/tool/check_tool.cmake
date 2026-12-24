# Runs the real program rakit-pack: its arguments, its two outputs and its exit
# codes. Windows and Linux both run this test, so it also shows that they make
# the same pack. Use: cmake -DTOOL=... -DPACKS=... -DWORK=... -P check_tool.cmake

# Runs the tool with the arguments after `expected_exit_code`, and checks the exit code.
# Gives the normal output in `output` and the error output in `problems`.
macro(run_tool expected_exit_code)
    execute_process(COMMAND "${TOOL}" ${ARGN}
        RESULT_VARIABLE exit_code OUTPUT_VARIABLE output ERROR_VARIABLE problems
        ENCODING UTF8)
    # Windows ends a line with two characters.
    string(REPLACE "\r\n" "\n" output "${output}")
    string(REPLACE "\r\n" "\n" problems "${problems}")
    if(NOT exit_code STREQUAL "${expected_exit_code}")
        message(FATAL_ERROR "rakit-pack ${ARGN}: exit code ${exit_code}, not "
            "${expected_exit_code}\n${output}${problems}")
    endif()
endmacro()

function(check_text what text expected)
    if(NOT text STREQUAL expected)
        message(FATAL_ERROR "${what}: '${text}', not '${expected}'")
    endif()
endfunction()

file(REMOVE_RECURSE "${WORK}")
# The names have letters that are not in the old character sets of Windows.
file(COPY "${PACKS}/version-1/" DESTINATION "${WORK}/menü 日本")
set(pack "${WORK}/日本.rkpk")

run_tool(0 make "${WORK}/menü 日本" "${pack}")
check_text("the output" "${output}" "${pack}: 9 files, 1284 bytes\n")
check_text("the error output" "${problems}" "")
execute_process(COMMAND "${CMAKE_COMMAND}" -E compare_files "${pack}" "${PACKS}/version-1.rkpk"
    RESULT_VARIABLE different)
if(different)
    message(FATAL_ERROR "the pack is not the stored pack")
endif()

run_tool(0 list "${pack}")
if(NOT output MATCHES "\n 14  menü.txt\n.*: 9 files, 429 bytes \\(the pack has 1284 bytes\\)\n$")
    message(FATAL_ERROR "wrong list: '${output}'")
endif()
check_text("the error output" "${problems}" "")
run_tool(0 check "${pack}")
check_text("the output" "${output}" "${pack}: 9 files, no damage\n")

run_tool(0 extract "${pack}" "${WORK}/out/ü")
check_text("the output" "${output}" "${WORK}/out/ü: 9 files, 429 bytes\n")
run_tool(0 make "${WORK}/out/ü" "${WORK}/again.rkpk")
execute_process(COMMAND "${CMAKE_COMMAND}" -E compare_files "${pack}" "${WORK}/again.rkpk"
    RESULT_VARIABLE different)
if(different)
    message(FATAL_ERROR "the pack of the extracted files is another pack")
endif()
run_tool(1 extract "${pack}" "${WORK}/out/ü")
check_text("the output" "${output}" "")
check_text("the error output" "${problems}" "rakit-pack: ${WORK}/out/ü: the folder is not empty\nrakit-pack: no file was extracted\n")
run_tool(1 check "${WORK}/none.rkpk")
check_text("the output" "${output}" "")
check_text("the error output" "${problems}" "rakit-pack: ${WORK}/none.rkpk: there is no such file\n")

run_tool(1 make "${WORK}/none" "${pack}")
check_text("the output" "${output}" "")
if(NOT problems MATCHES "/none: cannot read the folder: .*rakit-pack: no pack was made\n$")
    message(FATAL_ERROR "wrong error output: '${problems}'")
endif()

run_tool(2 make "${WORK}/menü 日本")
check_text("the output" "${output}" "")
check_text("the error output" "${problems}" "usage: rakit-pack make <folder> <pack>
       rakit-pack list <pack>
       rakit-pack extract <pack> <folder>
       rakit-pack check <pack>
")

file(REMOVE_RECURSE "${WORK}")
