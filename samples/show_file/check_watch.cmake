# Runs the watch mode of show_file while a loose file appears and disappears.
#   cmake -DPROGRAM=<show_file> -DDATA=<folder> -DWORK=<folder> -P check_watch.cmake
# The script also starts itself with -DCHANGE=ON, to change the file during the run.
cmake_minimum_required(VERSION 3.28)

set(_loose_file "${WORK}/loose/text/hello.txt")
set(_output "${WORK}/output.txt")

# Waits for a text in the output, so that a slow computer does not break the test.
function(wait_for text)
    foreach(_try RANGE 100)
        file(READ "${_output}" _shown)
        if(_shown MATCHES "${text}")
            return()
        endif()
        execute_process(COMMAND "${CMAKE_COMMAND}" -E sleep 0.05)
    endforeach()
endfunction()

if(CHANGE)
    wait_for("Hello from a loose file")
    file(WRITE "${_loose_file}" "A new text\n")
    wait_for("changed: [^\n]*\nA new text")
    file(REMOVE "${_loose_file}")
    return()
endif()

file(REMOVE_RECURSE "${WORK}")
file(MAKE_DIRECTORY "${WORK}/loose/text")
file(WRITE "${_output}" "")
# The two commands run at the same time.
execute_process(
    COMMAND "${CMAKE_COMMAND}" -DCHANGE=ON "-DWORK=${WORK}" -P "${CMAKE_CURRENT_LIST_FILE}"
    COMMAND "${PROGRAM}" --watch 4 "${DATA}" "${WORK}/loose" -- text/hello.txt
    OUTPUT_FILE "${_output}"
    RESULTS_VARIABLE _results)
file(READ "${_output}" _shown)
if(NOT _results STREQUAL "0;0")
    message(FATAL_ERROR "The programs gave ${_results}:\n${_shown}")
endif()
if(NOT _shown MATCHES "changed: [^\n]*\nA new text.*changed: [^\n]*\nHello")
    message(FATAL_ERROR "The program did not show each change:\n${_shown}")
endif()
