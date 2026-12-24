cmake_minimum_required(VERSION 3.28)

# The public header holds the version number.
file(STRINGS "${CMAKE_CURRENT_LIST_DIR}/include/rakit_pack.h" _version_lines
    REGEX "^#define RKPK_VERSION_(MAJOR|MINOR|PATCH) +[0-9]+")
foreach(_line IN LISTS _version_lines)
    if(_line MATCHES "^#define RKPK_VERSION_(MAJOR|MINOR|PATCH) +([0-9]+)")
        set(_version_${CMAKE_MATCH_1} "${CMAKE_MATCH_2}")
    endif()
endforeach()

project(rakit_pack
    VERSION ${_version_MAJOR}.${_version_MINOR}.${_version_PATCH}
    DESCRIPTION "Rakit Pack"
    LANGUAGES C CXX)

list(APPEND CMAKE_MODULE_PATH "${PROJECT_SOURCE_DIR}/cmake")
include(RakitBuild)

option(RAKIT_PACK_BUILD_TESTS "Build the tests of Rakit Pack" ${PROJECT_IS_TOP_LEVEL})
option(RAKIT_PACK_BUILD_TOOL "Build the tool rakit-pack, which makes packs" ${PROJECT_IS_TOP_LEVEL})
option(RAKIT_PACK_BUILD_SAMPLES "Build the sample programs" ${PROJECT_IS_TOP_LEVEL})
option(RAKIT_PACK_BUILD_SCREEN_SAMPLE
    "Build the sample with a screen and music (needs SDL3 3.4 or later; downloads Rakit UI and Rakit Audio)"
    OFF)
option(RAKIT_PACK_BUILD_FUZZER "Build the libFuzzer program of the pack reader (Clang or MSVC)" OFF)
option(RAKIT_PACK_BUILD_BENCHMARKS "Build the benchmarks of the C API (for development only)" OFF)

if(RAKIT_PACK_BUILD_FUZZER)
    # Coverage marks in all code, so that libFuzzer sees which paths a pack
    # takes. The program itself links the libFuzzer main (tests/CMakeLists.txt).
    if(MSVC)
        add_compile_options(/fsanitize-coverage=edge /fsanitize-coverage=inline-8bit-counters
            /fsanitize-coverage=trace-cmp /fsanitize-coverage=trace-div)
    else()
        add_compile_options(-fsanitize=fuzzer-no-link)
    endif()
endif()

# The core: all behavior, in C++. Internal; tests at module seams use it.
add_library(rakit_pack_core OBJECT
    src/core/context.cpp
    src/core/open_file_table.cpp
    src/core/pack_list.cpp
    src/core/path.cpp
    src/core/path_list.cpp
    src/core/source_list.cpp
    src/core/xxh64.cpp)
target_include_directories(rakit_pack_core PUBLIC include src)
target_compile_definitions(rakit_pack_core PRIVATE
    $<$<BOOL:${BUILD_SHARED_LIBS}>:RKPK_SHARED RKPK_BUILD>)

# The public library: the stable C API over the core.
add_library(rakit_pack
    src/capi/build_options.cpp
    src/capi/context.cpp
    src/capi/file.cpp
    src/capi/source.cpp
    src/capi/version.cpp
    $<TARGET_OBJECTS:rakit_pack_core>)
add_library(rakit::pack ALIAS rakit_pack)
target_include_directories(rakit_pack PRIVATE src)
rakit_configure_library(rakit_pack PREFIX RKPK VERSION ${PROJECT_VERSION})

# The desktop family files. Internal; their tests use them, also when the
# desktop part is a shared library, which does not export them.
add_library(rakit_pack_desktop_family OBJECT
    src/desktop/file_system.cpp
    src/desktop/native_path.cpp
    src/desktop/watch_list.cpp)
target_include_directories(rakit_pack_desktop_family PUBLIC src)

# The watch of loose files, with no C API. Internal; the tests give it fake file
# states and fake times.
add_library(rakit_pack_desktop_watch OBJECT src/desktop/loose_file_watch.cpp)
target_include_directories(rakit_pack_desktop_watch PUBLIC include src)

# Desktop part: the file functions for the operating system and the watch. The only module
# that calls the operating system, so it is a library of its own. The generic
# file code comes from the desktop family files
# (docs/adr/0005-desktop-helpers-as-family-files.md).
add_library(rakit_pack_desktop
    src/desktop/files.cpp
    src/desktop/folder_walk.cpp
    src/desktop/system_result.cpp
    src/desktop/watch.cpp
    $<TARGET_OBJECTS:rakit_pack_desktop_family>
    $<TARGET_OBJECTS:rakit_pack_desktop_watch>)
add_library(rakit::pack_desktop ALIAS rakit_pack_desktop)
target_include_directories(rakit_pack_desktop PRIVATE src)
rakit_configure_library(rakit_pack_desktop PREFIX RKPK_DESKTOP VERSION ${PROJECT_VERSION})
target_link_libraries(rakit_pack_desktop PUBLIC rakit_pack)

if(RAKIT_PACK_BUILD_TOOL)
    add_subdirectory(tool)
endif()

if(RAKIT_PACK_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()

if(RAKIT_PACK_BUILD_SAMPLES)
    add_subdirectory(samples)
endif()

if(RAKIT_PACK_BUILD_SCREEN_SAMPLE)
    add_subdirectory(samples/screen_and_music)
endif()

if(RAKIT_PACK_BUILD_BENCHMARKS)
    add_subdirectory(benchmarks)
endif()
