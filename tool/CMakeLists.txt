# The tool rakit-pack: it makes, lists, extracts and checks packs. It uses the operating system and the
# full standard library, so it is not in src/, which has the library only.

# All of the tool but its main(), so that the tests can use it. It has its own
# copy of the core and of the desktop file functions: the program then needs no
# shared library of Rakit Pack, and a shared library does not export the core.
add_library(rakit_pack_tool_parts STATIC
    check_command.cpp
    extract_command.cpp
    folder_scan.cpp
    list_command.cpp
    make_command.cpp
    pack_file.cpp
    pack_writer.cpp
    path_problems.cpp
    temporary_file.cpp
    text.cpp
    tool.cpp
    "${PROJECT_SOURCE_DIR}/src/desktop/files.cpp"
    "${PROJECT_SOURCE_DIR}/src/desktop/folder_walk.cpp"
    "${PROJECT_SOURCE_DIR}/src/desktop/system_result.cpp"
    $<TARGET_OBJECTS:rakit_pack_core>
    $<TARGET_OBJECTS:rakit_pack_desktop_family>)
target_include_directories(rakit_pack_tool_parts
    PUBLIC . "${PROJECT_SOURCE_DIR}/include" "${PROJECT_SOURCE_DIR}/src")

add_executable(rakit_pack_tool main.cpp)
target_link_libraries(rakit_pack_tool PRIVATE rakit_pack_tool_parts)
set_target_properties(rakit_pack_tool PROPERTIES OUTPUT_NAME rakit-pack)
install(TARGETS rakit_pack_tool RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
