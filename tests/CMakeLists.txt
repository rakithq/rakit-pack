add_library(rakit_test_runner STATIC support/rakit_test_main.cpp)
target_include_directories(rakit_test_runner PUBLIC support)

# Self-test of the test runner.
add_executable(rakit_test_runner_cases runner/runner_cases.cpp)
target_link_libraries(rakit_test_runner_cases PRIVATE rakit_test_runner)
add_executable(rakit_test_runner_no_cases runner/no_cases.cpp)
target_link_libraries(rakit_test_runner_no_cases PRIVATE rakit_test_runner)
add_test(NAME rakit_test_runner_self_test
    COMMAND ${CMAKE_COMMAND}
        -DCASES=$<TARGET_FILE:rakit_test_runner_cases>
        -DNO_CASES=$<TARGET_FILE:rakit_test_runner_no_cases>
        -P ${CMAKE_CURRENT_SOURCE_DIR}/runner/check_runner.cmake)

# Shared test code (docs/adr/0004-family-files-copied-into-each-library.md):
# the golden file compare and the counter of the global operator new. A test
# program that links the counter counts all its calls to operator new.
add_library(rakit_test_golden STATIC support/golden.cpp)
target_include_directories(rakit_test_golden PUBLIC support)
# The golden compare uses the standard C file functions, which MSVC marks as
# deprecated.
target_compile_definitions(rakit_test_golden PRIVATE
    $<$<CXX_COMPILER_ID:MSVC>:_CRT_SECURE_NO_WARNINGS>)
add_library(rakit_test_new_counter STATIC support/global_new_counter.cpp)
target_include_directories(rakit_test_new_counter PUBLIC support)

# Self-test of the shared test code.
rakit_add_test(rakit_test_support_self_test
    SOURCES runner/support_cases.cpp
    LIBRARIES rakit_test_golden rakit_test_new_counter)
target_compile_definitions(rakit_test_support_self_test PRIVATE
    RAKIT_TEST_GOLDEN_DIR="${CMAKE_CURRENT_SOURCE_DIR}/runner/golden"
    $<$<CXX_COMPILER_ID:MSVC>:_CRT_SECURE_NO_WARNINGS>)

# Tests of the check scripts, with fake tools. They need a POSIX shell.
if(NOT WIN32)
    add_test(NAME rakit_check_scripts_test
        COMMAND sh ${CMAKE_CURRENT_SOURCE_DIR}/scripts/check_scripts.sh ${PROJECT_SOURCE_DIR})
    add_test(NAME rakit_check_install_packages_test
        COMMAND sh ${CMAKE_CURRENT_SOURCE_DIR}/scripts/check_install_packages.sh
            ${PROJECT_SOURCE_DIR})
    add_test(NAME rakit_check_family_files_test
        COMMAND sh ${CMAKE_CURRENT_SOURCE_DIR}/scripts/check_family_files.sh ${PROJECT_SOURCE_DIR})
    add_test(NAME rakit_check_desktop_includes_test
        COMMAND sh ${CMAKE_CURRENT_SOURCE_DIR}/scripts/check_desktop_includes.sh
            ${PROJECT_SOURCE_DIR})
    # No core file of this library includes a desktop header
    # (the desktop helpers ADR in docs/adr).
    add_test(NAME rakit_check_desktop_includes
        COMMAND sh ${PROJECT_SOURCE_DIR}/scripts/check-desktop-includes.sh
        WORKING_DIRECTORY ${PROJECT_SOURCE_DIR})
    add_test(NAME rakit_check_build_options_test
        COMMAND sh ${CMAKE_CURRENT_SOURCE_DIR}/scripts/check_build_options.sh ${PROJECT_SOURCE_DIR})
    # The --options mode of the ABI check, with fake tools. It needs git.
    find_package(Git)
    if(Git_FOUND)
        add_test(NAME rakit_check_abi_check_test
            COMMAND sh ${CMAKE_CURRENT_SOURCE_DIR}/scripts/check_abi_check.sh ${PROJECT_SOURCE_DIR})
    endif()
    # The build options of this library are in all the places that they must
    # be in, and no public header reads them (docs/c-api-rules.md, section 10).
    add_test(NAME rakit_check_build_options
        COMMAND sh ${PROJECT_SOURCE_DIR}/scripts/check-build-options.sh
        WORKING_DIRECTORY ${PROJECT_SOURCE_DIR})
endif()

# Test of the changelog script, in a new git repository. It needs a POSIX
# shell and git.
find_package(Git)
if(Git_FOUND AND NOT WIN32)
    add_test(NAME rakit_check_changelog_test
        COMMAND sh ${CMAKE_CURRENT_SOURCE_DIR}/scripts/check_changelog.sh ${PROJECT_SOURCE_DIR})
endif()

# Tests of the ABI struct check, with small ABI files. They need Python 3.
find_package(Python3 COMPONENTS Interpreter)
if(Python3_FOUND AND NOT WIN32)
    add_test(NAME rakit_check_abi_structs_test
        COMMAND sh ${CMAKE_CURRENT_SOURCE_DIR}/scripts/check_abi_structs.sh ${PROJECT_SOURCE_DIR})
endif()

# The stored pack is the one that its script makes from docs/pack-format.md,
# with no code of the library.
if(Python3_FOUND AND NOT WIN32)
    add_test(NAME rakit_pack_stored_pack
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/packs/make_version_1.py)
endif()

# Test of the benchmark comparison, with fake benchmark programs. It needs
# Python 3.
if(Python3_FOUND AND NOT WIN32)
    add_test(NAME rakit_check_compare_benchmarks_test
        COMMAND sh ${CMAKE_CURRENT_SOURCE_DIR}/scripts/check_compare_benchmarks.sh
            ${PROJECT_SOURCE_DIR})
endif()

# The library gets no memory from the heap (docs/c-api-rules.md, rule 7.2),
# and a self-test shows that the check finds heap calls.
rakit_add_heap_check(rakit_pack_heap_check TARGETS rakit_pack rakit_pack_core)
add_library(rakit_heap_check_fixture OBJECT support/heap_check_fixture.cpp)
rakit_add_heap_check(rakit_heap_check_self_test TARGETS rakit_heap_check_fixture
    EXPECT_HEAP_CALLS)

# Headless test host: the host side of the C API (counting allocator and file
# functions with files in memory).
add_library(rakit_pack_test_host STATIC support/test_host.cpp)
target_include_directories(rakit_pack_test_host PUBLIC support)
target_link_libraries(rakit_pack_test_host PUBLIC rakit::pack)

# Main seam: the public C API, used the way a host uses it. To make
# broken packs, the tests take the checksum and the byte order from the core.
rakit_add_test(rakit_pack_capi_tests
    SOURCES
        capi/build_options_tests.cpp
        capi/context_tests.cpp
        capi/list_tests.cpp
        capi/load_tests.cpp
        capi/lookup_tests.cpp
        capi/open_file_tests.cpp
        capi/pack_tests.cpp
        capi/search_tests.cpp
        capi/source_tests.cpp
        capi/version_tests.cpp
    LIBRARIES rakit_pack_core rakit_pack_test_host rakit_test_new_counter)
# The bits that rkpk_get_build_options() must give for the CMake options of
# this build. Rakit Pack has no build options.
target_compile_definitions(rakit_pack_capi_tests PRIVATE
    RAKIT_TEST_BUILD_OPTIONS=0U
    RAKIT_TEST_PACKS_DIR="${CMAKE_CURRENT_SOURCE_DIR}/packs")

# Module seams: the pack reader, the path rules and the checksum.
rakit_add_test(rakit_pack_core_tests
    SOURCES
        core/pack_list_tests.cpp
        core/path_tests.cpp
        core/xxh64_tests.cpp
    LIBRARIES rakit_pack_core rakit_pack_test_host)
target_compile_definitions(rakit_pack_core_tests PRIVATE
    RAKIT_TEST_PACKS_DIR="${CMAKE_CURRENT_SOURCE_DIR}/packs")

# The fuzz test of the pack reader: broken packs from the stored pack, with a
# fixed seed.
add_library(rakit_pack_fuzz STATIC fuzz/pack_fuzz.cpp)
target_include_directories(rakit_pack_fuzz PUBLIC fuzz)
target_link_libraries(rakit_pack_fuzz PUBLIC rakit_pack_core rakit_pack_test_host)
rakit_add_test(rakit_pack_fuzz_tests
    SOURCES fuzz/fuzz_tests.cpp
    LIBRARIES rakit_pack_fuzz)
target_compile_definitions(rakit_pack_fuzz_tests PRIVATE
    RAKIT_TEST_PACKS_DIR="${CMAKE_CURRENT_SOURCE_DIR}/packs")

# The libFuzzer program of the same check.
if(RAKIT_PACK_BUILD_FUZZER)
    add_executable(rakit_pack_fuzzer fuzz/libfuzzer_main.cpp)
    target_link_libraries(rakit_pack_fuzzer PRIVATE rakit_pack_fuzz)
    if(MSVC)
        target_compile_options(rakit_pack_fuzzer PRIVATE /fsanitize=fuzzer)
    else()
        target_compile_options(rakit_pack_fuzzer PRIVATE -fsanitize=fuzzer)
        target_link_options(rakit_pack_fuzzer PRIVATE -fsanitize=fuzzer)
    endif()
endif()

if(RAKIT_PACK_BUILD_TOOL)
    # Module seam: the pack writer. Tool seam: rakit-pack with real folders, its
    # output and its exit codes.
    rakit_add_test(rakit_pack_tool_tests
        SOURCES
            tool/check_tests.cpp
            tool/command_line_tests.cpp
            tool/extract_tests.cpp
            tool/list_tests.cpp
            tool/make_tests.cpp
            tool/pack_writer_tests.cpp
            tool/path_problems_tests.cpp
            tool/text_tests.cpp
            support/debug_reports.cpp
        LIBRARIES rakit_pack_tool_parts)
    target_compile_definitions(rakit_pack_tool_tests PRIVATE
        RAKIT_TEST_PACKS_DIR="${CMAKE_CURRENT_SOURCE_DIR}/packs")
    add_test(NAME rakit_pack_tool_program
        COMMAND ${CMAKE_COMMAND}
            -DTOOL=$<TARGET_FILE:rakit_pack_tool>
            -DPACKS=${CMAKE_CURRENT_SOURCE_DIR}/packs
            -DWORK=${CMAKE_CURRENT_BINARY_DIR}/tool_program
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tool/check_tool.cmake)
endif()

# These programs take less than a second. Without a limit, a hang on a CI
# runner shows its test only after 25 minutes.
set_tests_properties(rakit_pack_capi_tests rakit_pack_core_tests rakit_pack_fuzz_tests
    PROPERTIES TIMEOUT 120)
if(RAKIT_PACK_BUILD_TOOL)
    set_tests_properties(rakit_pack_tool_tests rakit_pack_tool_program PROPERTIES TIMEOUT 120)
endif()

# The desktop part with real files, and the desktop family files with real files
# and fake file states (the desktop helpers ADR in docs/adr). To make packs, the
# tests take the checksum and the byte order from the core.
find_package(Threads REQUIRED)
rakit_add_test(rakit_pack_desktop_tests
    SOURCES
        desktop/file_system_tests.cpp
        desktop/files_tests.cpp
        desktop/folder_walk_tests.cpp
        desktop/watch_list_tests.cpp
        desktop/watch_tests.cpp
    LIBRARIES
        rakit::pack_desktop
        rakit_pack_desktop_watch
        rakit_pack_desktop_family
        rakit_pack_core
        rakit_pack_test_host
        rakit_test_new_counter
        Threads::Threads)

# Many threads with one context, with files in memory and with the desktop file
# functions. CI runs it with ThreadSanitizer too: the ci-tsan preset builds and
# runs only this program. It has no counter of the global operator new, because
# the runtime of the sanitizer has its own.
rakit_add_test(rakit_pack_thread_tests
    SOURCES capi/thread_tests.cpp
    LIBRARIES
        rakit::pack
        rakit::pack_desktop
        rakit_pack_desktop_family
        rakit_pack_desktop_watch
        rakit_pack_core
        rakit_pack_test_host
        Threads::Threads)
# The test needs the processor for its threads, so no other test runs at the same
# time.
set_tests_properties(rakit_pack_thread_tests PROPERTIES RUN_SERIAL ON TIMEOUT 300)

# A C program that uses the C API. It checks that the headers are valid C11 and
# that a C host can link the libraries.
add_executable(rakit_pack_c_host capi/c_host.c)
target_link_libraries(rakit_pack_c_host PRIVATE rakit::pack rakit::pack_desktop)
set_target_properties(rakit_pack_c_host PROPERTIES LINKER_LANGUAGE CXX)
add_test(NAME rakit_pack_c_host COMMAND rakit_pack_c_host)

# The library built as another build system builds it, with a user config
# file and none of the CMake files of the library (docs/c-api-rules.md,
# section 10). The first test checks the build options of the result. The
# second one gives a user config file that stops the build with a message,
# to show that the library reads the file.
set(_foreign_build_options
    -DCMAKE_BUILD_TYPE=Debug
    "-DCMAKE_C_COMPILER=${CMAKE_C_COMPILER}"
    "-DCMAKE_CXX_COMPILER=${CMAKE_CXX_COMPILER}"
    "-DCMAKE_C_COMPILER_LAUNCHER=${CMAKE_C_COMPILER_LAUNCHER}"
    "-DCMAKE_CXX_COMPILER_LAUNCHER=${CMAKE_CXX_COMPILER_LAUNCHER}"
    "-DRAKIT_SOURCE_DIR=${PROJECT_SOURCE_DIR}")
add_test(NAME rakit_pack_foreign_build
    COMMAND ${CMAKE_CTEST_COMMAND}
        --build-and-test "${CMAKE_CURRENT_SOURCE_DIR}/foreign_build"
            "${CMAKE_CURRENT_BINARY_DIR}/foreign_build"
        --build-generator "${CMAKE_GENERATOR}"
        --build-options ${_foreign_build_options}
            "-DRAKIT_USER_CONFIG=${CMAKE_CURRENT_SOURCE_DIR}/foreign_build/user_config.h"
            -DRAKIT_EXPECTED_BUILD_OPTIONS=0U
        --test-command ${CMAKE_CTEST_COMMAND} --output-on-failure)
add_test(NAME rakit_pack_user_config_read
    COMMAND ${CMAKE_CTEST_COMMAND}
        --build-and-test "${CMAKE_CURRENT_SOURCE_DIR}/foreign_build"
            "${CMAKE_CURRENT_BINARY_DIR}/user_config_read"
        --build-generator "${CMAKE_GENERATOR}"
        --build-options ${_foreign_build_options}
            "-DRAKIT_USER_CONFIG=${CMAKE_CURRENT_SOURCE_DIR}/foreign_build/user_config_error.h")
set_tests_properties(rakit_pack_user_config_read PROPERTIES
    PASS_REGULAR_EXPRESSION "rakit test: the library reads the user config file")
