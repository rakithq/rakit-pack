# The commit of the benchmark build, for the results: a header that
# write_commit.cmake writes again at each build. The script gets the git that
# the configure found: in script mode, CMake does not search the places of a
# Git for Windows install, only PATH.
find_package(Git QUIET)
set(RAKIT_BENCH_COMMIT_DIR "${CMAKE_CURRENT_BINARY_DIR}/commit")
add_custom_target(rakit_bench_commit
    COMMAND "${CMAKE_COMMAND}" -DSOURCE_DIR=${PROJECT_SOURCE_DIR}
        -DGIT_EXECUTABLE=${GIT_EXECUTABLE}
        -DOUTPUT=${RAKIT_BENCH_COMMIT_DIR}/bench_commit.hpp
        -P "${CMAKE_CURRENT_SOURCE_DIR}/write_commit.cmake"
    BYPRODUCTS "${RAKIT_BENCH_COMMIT_DIR}/bench_commit.hpp"
    VERBATIM)

# The writer of the tool makes the pack, and the core has its checksum. The
# benchmarks call only the public C API.
add_executable(rakit_pack_benchmarks
    capi/capi_benchmarks.cpp
    "${PROJECT_SOURCE_DIR}/tool/pack_writer.cpp")
target_link_libraries(rakit_pack_benchmarks PRIVATE
    rakit_pack_core rakit::pack rakit::pack_desktop)
target_include_directories(rakit_pack_benchmarks PRIVATE
    "${RAKIT_BENCH_COMMIT_DIR}"
    "${PROJECT_SOURCE_DIR}/tool"
    "${PROJECT_SOURCE_DIR}/tests/support")
# The benchmarks use the standard C file functions, which MSVC marks as
# deprecated.
target_compile_definitions(rakit_pack_benchmarks PRIVATE
    $<$<CXX_COMPILER_ID:MSVC>:_CRT_SECURE_NO_WARNINGS>)
add_dependencies(rakit_pack_benchmarks rakit_bench_commit)
