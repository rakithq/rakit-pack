# Sample programs.

# show_file: loads files from folders and packs and shows them.
add_executable(show_file show_file/main.c)
target_link_libraries(show_file PRIVATE rakit::pack rakit::pack_desktop)
# The static Rakit Pack libraries need the C++ standard library.
set_target_properties(show_file PROPERTIES LINKER_LANGUAGE CXX)
if(MSVC)
    # With this manifest, Windows gives the command line as UTF-8, as the C API
    # takes it.
    target_sources(show_file PRIVATE show_file/utf8.manifest)
endif()

if(RAKIT_PACK_BUILD_TESTS)
    set(_show_file_data "${CMAKE_CURRENT_SOURCE_DIR}/show_file/data")
    add_test(NAME sample_show_file
        COMMAND show_file "${_show_file_data}" text/hello.txt /level/first.txt)
    # The program also shows why a file did not load. CTest looks only at the
    # text here, not at the exit code.
    add_test(NAME sample_show_file_not_found
        COMMAND show_file "${_show_file_data}" text/missing.txt)
    set_tests_properties(sample_show_file_not_found PROPERTIES
        PASS_REGULAR_EXPRESSION "text/missing.txt: not found")
    set(_show_file_pack "${PROJECT_SOURCE_DIR}/tests/packs/version-1.rkpk")
    add_test(NAME sample_show_file_pack
        COMMAND show_file "${_show_file_pack}" text/lines.txt a/b.txt empty.bin)
    # The first and the last source have this file, and the last one wins.
    set(_show_file_patch "${CMAKE_CURRENT_SOURCE_DIR}/show_file/patch")
    add_test(NAME sample_show_file_sources
        COMMAND show_file "${_show_file_data}" "${_show_file_pack}" "${_show_file_patch}" --
            text/hello.txt)
    set_tests_properties(sample_show_file_sources PROPERTIES
        PASS_REGULAR_EXPRESSION "Hello from the patch")
    # The watch mode shows a new loose file, and the old file again after its delete.
    add_test(NAME sample_show_file_watch
        COMMAND "${CMAKE_COMMAND}" "-DPROGRAM=$<TARGET_FILE:show_file>"
            "-DDATA=${_show_file_data}" "-DWORK=${CMAKE_CURRENT_BINARY_DIR}/show_file_watch"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/show_file/check_watch.cmake")
    add_test(NAME sample_show_file_watch_wrong_time
        COMMAND show_file --watch 1s "${_show_file_data}" -- text/hello.txt)
    set_tests_properties(sample_show_file_watch_wrong_time PROPERTIES
        PASS_REGULAR_EXPRESSION "usage: show_file")
    # A command line that is not UTF-8 would break the path rules.
    add_test(NAME sample_show_file_utf8
        COMMAND show_file "${_show_file_data}" text/menü.txt)
    set_tests_properties(sample_show_file_utf8 PROPERTIES
        PASS_REGULAR_EXPRESSION "text/men.*: not found")
endif()
