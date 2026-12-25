# The library as another build system builds it: a plain list of the source
# files, the include folders and a user config file, with none of the CMake
# files or options of the library (docs/c-api-rules.md, section 10). The tests
# rakit_pack_foreign_build and rakit_pack_user_config_read build this
# project with `ctest --build-and-test`.
#
# Cache variables:
#   RAKIT_SOURCE_DIR              the source folder of the library
#   RAKIT_USER_CONFIG             the user config file (RKPK_USER_CONFIG)
#   RAKIT_EXPECTED_BUILD_OPTIONS  the bits that rkpk_get_build_options() must
#                                 give for the options of that file
cmake_minimum_required(VERSION 3.28)
project(rakit_pack_foreign_build LANGUAGES C CXX)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
# The library does not use C++ modules, so skip the module dependency scan.
set(CMAKE_CXX_SCAN_FOR_MODULES OFF)

set(RAKIT_SOURCE_DIR "" CACHE PATH "The source folder of the library")
set(RAKIT_USER_CONFIG "" CACHE FILEPATH "The user config file")
set(RAKIT_EXPECTED_BUILD_OPTIONS "0U" CACHE STRING
    "The bits that rkpk_get_build_options() must give")

add_library(foreign_rakit_pack STATIC
    "${RAKIT_SOURCE_DIR}/src/capi/build_options.cpp"
    "${RAKIT_SOURCE_DIR}/src/capi/context.cpp"
    "${RAKIT_SOURCE_DIR}/src/capi/file.cpp"
    "${RAKIT_SOURCE_DIR}/src/capi/source.cpp"
    "${RAKIT_SOURCE_DIR}/src/capi/version.cpp"
    "${RAKIT_SOURCE_DIR}/src/core/context.cpp"
    "${RAKIT_SOURCE_DIR}/src/core/open_file_table.cpp"
    "${RAKIT_SOURCE_DIR}/src/core/pack_list.cpp"
    "${RAKIT_SOURCE_DIR}/src/core/path.cpp"
    "${RAKIT_SOURCE_DIR}/src/core/path_list.cpp"
    "${RAKIT_SOURCE_DIR}/src/core/source_list.cpp"
    "${RAKIT_SOURCE_DIR}/src/core/xxh64.cpp")
target_include_directories(foreign_rakit_pack
    PUBLIC "${RAKIT_SOURCE_DIR}/include"
    PRIVATE "${RAKIT_SOURCE_DIR}/src")
target_compile_definitions(foreign_rakit_pack PRIVATE "RKPK_USER_CONFIG=\"${RAKIT_USER_CONFIG}\"")

add_executable(foreign_host foreign_host.c)
target_link_libraries(foreign_host PRIVATE foreign_rakit_pack)
target_compile_definitions(foreign_host PRIVATE
    "RAKIT_EXPECTED_BUILD_OPTIONS=${RAKIT_EXPECTED_BUILD_OPTIONS}")
# The static library needs the C++ standard library.
set_target_properties(foreign_host PROPERTIES LINKER_LANGUAGE CXX)

enable_testing()
add_test(NAME foreign_host COMMAND foreign_host)
