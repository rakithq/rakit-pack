# screen_and_music: a Rakit UI screen and music with Rakit Audio, all from one pack
# (docs/adr/0013-sample-with-other-libraries-is-off-by-default.md).

if(NOT RAKIT_PACK_BUILD_TOOL)
    message(FATAL_ERROR "RAKIT_PACK_BUILD_SCREEN_SAMPLE needs the tool that makes the pack: "
        "set RAKIT_PACK_BUILD_TOOL to ON")
endif()

# 3.4 is the first version with SDL_SavePNG.
find_package(SDL3 3.4 REQUIRED CONFIG COMPONENTS SDL3)

# Released versions only. CMake checks the SHA-256 of each archive. SYSTEM: the warnings
# of Rakit Pack do not apply to their headers.
include(FetchContent)
FetchContent_Declare(rakit_ui
    URL https://github.com/rakithq/rakit-ui/archive/refs/tags/v0.6.0.tar.gz
    URL_HASH SHA256=83a4085cdb70e371eb71818cf170fc175a7e9d497941cedcc8bb0793119c8d7d
    EXCLUDE_FROM_ALL SYSTEM)
set(RAKIT_AUDIO_BUILD_SDL3 ON)
FetchContent_Declare(rakit_audio
    URL https://github.com/rakithq/rakit-audio/archive/refs/tags/v0.4.0.tar.gz
    URL_HASH SHA256=2e5514a10a395dcbade0611a3461017ccbb48161ad752b2370bf6754197da491
    EXCLUDE_FROM_ALL SYSTEM)
# Their folders inherit the compile options of this one. A newer compiler can have a new
# warning for a released version, so warnings are errors only in the code of Rakit Pack.
get_directory_property(_compile_options COMPILE_OPTIONS)
set(_library_options "${_compile_options}")
list(REMOVE_ITEM _library_options -Werror /WX)
set_directory_properties(PROPERTIES COMPILE_OPTIONS "${_library_options}")
set(RAKIT_WARNINGS_AS_ERRORS OFF)
FetchContent_MakeAvailable(rakit_ui rakit_audio)
unset(RAKIT_WARNINGS_AS_ERRORS)
set_directory_properties(PROPERTIES COMPILE_OPTIONS "${_compile_options}")

# The pack is in a folder of its own, because the loose files go next to it.
set(_sample_folder "${CMAKE_CURRENT_BINARY_DIR}")
set(_pack "${_sample_folder}/data/player.rkpk")
file(GLOB_RECURSE _data_files CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/data/*")
add_custom_command(
    OUTPUT "${_pack}"
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${_sample_folder}/data"
    COMMAND rakit_pack_tool make "${CMAKE_CURRENT_SOURCE_DIR}/data" "${_pack}"
    DEPENDS ${_data_files}
    COMMENT "Making the pack of the sample"
    VERBATIM)
add_custom_target(screen_and_music_pack DEPENDS "${_pack}")

# All of the sample but its window, so that the test can use it.
add_library(screen_and_music_player STATIC
    audio_files.c
    game_files.c
    player.c
    ui_files.c)
target_include_directories(screen_and_music_player PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(screen_and_music_player PUBLIC
    rakit::pack rakit::pack_desktop rakit::ui rakit::audio SDL3::SDL3)

add_executable(screen_and_music main.c)
target_link_libraries(screen_and_music PRIVATE
    screen_and_music_player rakit::ui_opengl rakit::audio_sdl3)
set_target_properties(screen_and_music PROPERTIES
    LINKER_LANGUAGE CXX
    RUNTIME_OUTPUT_DIRECTORY "${_sample_folder}")
add_dependencies(screen_and_music screen_and_music_pack)
rakit_audio_copy_sdl3_library(screen_and_music)

if(RAKIT_PACK_BUILD_TESTS)
    add_executable(screen_and_music_test player_test.c)
    target_link_libraries(screen_and_music_test PRIVATE screen_and_music_player)
    set_target_properties(screen_and_music_test PROPERTIES
        LINKER_LANGUAGE CXX
        RUNTIME_OUTPUT_DIRECTORY "${_sample_folder}")
    # screen_and_music also puts the SDL3 library into the folder.
    add_dependencies(screen_and_music_test screen_and_music)
    add_test(NAME sample_screen_and_music
        COMMAND screen_and_music_test "${_pack}" "${_sample_folder}/test")
    set_tests_properties(sample_screen_and_music PROPERTIES TIMEOUT 120)
endif()
