# A screen, music and a loading thread

This page shows how [Rakit UI](https://github.com/rakithq/rakit-ui) and
[Rakit Audio](https://github.com/rakithq/rakit-audio) get their files from a pack:
the HTML, CSS and fonts of a screen, and music that a loading thread reads while it
plays. Read [Getting started](getting-started.md) first.

Rakit Pack does not depend on the two libraries, and they do not depend on it. The
code that connects them is in the sample
[screen_and_music](../samples/screen_and_music/main.c). It is example code, so copy
it into your game and change it as you need.

## What you need

- The tools of [Getting started](getting-started.md#what-you-need).
- SDL3 3.4 or later, for the window, the audio device and the threads. An engine
  with its own ones replaces the SDL3 calls. For Windows, get the file
  `SDL3-devel-<version>-VC.zip` from the
  [releases of SDL](https://github.com/libsdl-org/SDL/releases), and extract it.
- A GPU driver with OpenGL 3.3, on Windows or Linux.
- An audio device. The program of this page stops when there is none. The sample goes
  on with no sound.
- A network connection for the first configure.

## Make the project

Make a folder with these files:

```text
my_screen/
  CMakeLists.txt
  main.c
  audio_files.c  audio_files.h
  game_files.c   game_files.h
  ui_files.c     ui_files.h
  data/
    audio/events.toml
    audio/night_drive.ogg
    ui/menu.html
    ui/menu.css
    ui/fonts/ChakraPetch-Medium.ttf
```

Copy these files from the folder
[samples/screen_and_music](../samples/screen_and_music) of this repository:

- The six files `audio_files`, `game_files` and `ui_files`, each with `.c` and `.h`.
- `data/audio/night_drive.ogg` and `data/ui/fonts/ChakraPetch-Medium.ttf`. Their
  licences are in [LICENSE.md](../samples/screen_and_music/data/LICENSE.md).

**CMakeLists.txt**

```cmake
cmake_minimum_required(VERSION 3.28)
project(my_screen LANGUAGES C CXX)

find_package(SDL3 3.4 REQUIRED CONFIG COMPONENTS SDL3)

include(FetchContent)
set(RAKIT_PACK_BUILD_TOOL ON)
FetchContent_Declare(rakit_pack
    GIT_REPOSITORY https://github.com/rakithq/rakit-pack.git
    GIT_TAG v0.1.0
    GIT_SHALLOW ON
    EXCLUDE_FROM_ALL)
FetchContent_Declare(rakit_ui
    GIT_REPOSITORY https://github.com/rakithq/rakit-ui.git
    GIT_TAG v0.6.0
    GIT_SHALLOW ON
    EXCLUDE_FROM_ALL)
# This option builds the audio device of SDL3.
set(RAKIT_AUDIO_BUILD_SDL3 ON)
FetchContent_Declare(rakit_audio
    GIT_REPOSITORY https://github.com/rakithq/rakit-audio.git
    GIT_TAG v0.4.0
    GIT_SHALLOW ON
    EXCLUDE_FROM_ALL)
FetchContent_MakeAvailable(rakit_pack rakit_ui rakit_audio)

add_executable(my_screen main.c audio_files.c game_files.c ui_files.c)
target_link_libraries(my_screen PRIVATE
    rakit::pack rakit::pack_desktop
    rakit::ui rakit::ui_opengl
    rakit::audio rakit::audio_sdl3
    SDL3::SDL3)
set_target_properties(my_screen PROPERTIES LINKER_LANGUAGE CXX)
# On Windows, this puts SDL3.dll next to the program.
rakit_audio_copy_sdl3_library(my_screen)

# The pack is in a folder of its own, because the loose files go next to it. The text file
# has the names of the files, so that the pack also changes after a delete.
set(game_pack "${CMAKE_CURRENT_BINARY_DIR}/data/game.rkpk")
file(GLOB_RECURSE data_files CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/data/*")
file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/data_files.txt" CONTENT "${data_files}")
add_custom_command(
    OUTPUT "${game_pack}"
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${CMAKE_CURRENT_BINARY_DIR}/data"
    COMMAND rakit_pack_tool make "${CMAKE_CURRENT_SOURCE_DIR}/data" "${game_pack}"
    DEPENDS ${data_files} "${CMAKE_CURRENT_BINARY_DIR}/data_files.txt"
    VERBATIM)
add_custom_target(game_pack ALL DEPENDS "${game_pack}")
```

**data/ui/menu.html**

```html
<!DOCTYPE html>
<html>
<head>
  <meta charset="utf-8">
  <title>Night Drive</title>
  <link rel="stylesheet" href="menu.css">
</head>
<body>
  <h1>Night Drive</h1>
  <p>This screen and its music come from one pack.</p>
</body>
</html>
```

**data/ui/menu.css**

```css
@font-face { font-family: "Chakra Petch"; src: url(fonts/ChakraPetch-Medium.ttf); }

body { margin: 0; height: 100vh; display: flex; flex-direction: column; align-items: center;
       justify-content: center; font-family: "Chakra Petch"; font-size: 24px; color: #f4ecff;
       background-color: #1a0d3d; }
h1 { margin: 0; font-size: 72px; font-weight: normal; color: #ff4fa3; }
```

**data/audio/events.toml**

```toml
[events.music]
sounds = ["night_drive.ogg"]
load = "stream"
loop = true
```

With `load = "stream"`, Rakit Audio does not load the full file. It reads the next
parts while the music plays.

## The program

**main.c**

```c
/* A screen of Rakit UI and music of Rakit Audio, all from one pack. */
#include "audio_files.h"
#include "game_files.h"
#include "rakit_audio.h"
#include "rakit_audio_sdl3.h"
#include "rakit_ui.h"
#include "rakit_ui_opengl.h"
#include "ui_files.h"

#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>

typedef struct game {
    SDL_Window* window;
    SDL_GLContext gl;
    rkui_opengl_renderer* renderer;
    game_files files;
    audio_files loading;
    rkau_context* audio;
    rkau_sdl3_device* device;
    rkui_context* ui;
} game;

/* Rakit UI and Rakit Audio get their memory here. Their tags have the same type. */
static void* allocate(void* user_data, size_t size, size_t alignment, uint32_t tag) {
    (void)user_data;
    (void)tag;
    return SDL_aligned_alloc(alignment, size);
}

static void deallocate(void* user_data, void* memory, size_t size, size_t alignment,
                       uint32_t tag) {
    (void)user_data;
    (void)size;
    (void)alignment;
    (void)tag;
    SDL_aligned_free(memory);
}

/* The warnings and errors in the HTML, CSS and TOML files. */
static void report_ui(void* user_data, const rkui_diagnostic* diagnostic) {
    (void)user_data;
    SDL_Log("%.*s:%u: %.*s", (int)diagnostic->file_length, diagnostic->file,
            (unsigned)diagnostic->line, (int)diagnostic->message_length, diagnostic->message);
}

static void report_audio(void* user_data, const rkau_diagnostic* diagnostic) {
    (void)user_data;
    SDL_Log("%.*s:%u: %.*s", (int)diagnostic->file_length, diagnostic->file,
            (unsigned)diagnostic->line, (int)diagnostic->message_length, diagnostic->message);
}

static rkui_opengl_function get_gl_function(const char* name) {
    return SDL_GL_GetProcAddress(name);
}

static bool open_window(game* game) {
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
    game->window = SDL_CreateWindow("Night Drive", 960, 540, SDL_WINDOW_OPENGL);
    game->gl = game->window != NULL ? SDL_GL_CreateContext(game->window) : NULL;
    if (game->gl == NULL) {
        return false;
    }
    /* Wait for the display in each frame, when the driver can do it. */
    SDL_GL_SetSwapInterval(1);
    return rkui_opengl_renderer_create(get_gl_function, &game->renderer) == RKUI_OK;
}

/* Opens data/game.rkpk in the folder of the program. */
static bool open_pack(game* game) {
    char* pack = NULL;
    if (SDL_asprintf(&pack, "%sdata/game.rkpk", SDL_GetBasePath()) < 0) {
        return false;
    }
    const bool is_open = game_files_open(&game->files, pack);
    SDL_free(pack);
    return is_open;
}

static bool start_music(game* game) {
    rkau_context_desc desc = {0};
    desc.struct_size = sizeof(desc);
    desc.version = RKAU_VERSION;
    desc.allocator.allocate = allocate;
    desc.allocator.deallocate = deallocate;
    desc.diagnostics.report = report_audio;
    rkau_event_id music = 0;
    if (rkau_sdl3_get_default_format(&desc.sample_rate, &desc.channel_count) != RKAU_OK ||
        !audio_files_start(&game->loading, game->files.context)) {
        return false;
    }
    /* Event files and short sounds load at once. Music goes through the loading thread. */
    desc.files = audio_files_get_interface(&game->loading);
    desc.streams = audio_files_get_streams(&game->loading);
    return rkau_context_create(&desc, &game->audio) == RKAU_OK &&
           rkau_event_file_load(game->audio, "audio/events.toml", 17) == RKAU_OK &&
           rkau_event_find(game->audio, "music", 5, &music) == RKAU_OK &&
           rkau_event_play(game->audio, music, NULL) == RKAU_OK &&
           rkau_sdl3_device_open(game->audio, desc.sample_rate, desc.channel_count,
                                 &game->device) == RKAU_OK;
}

static bool load_screen(game* game) {
    rkui_document screen = 0;
    rkui_context_desc desc = {0};
    desc.struct_size = sizeof(desc);
    desc.version = RKUI_VERSION;
    desc.allocator.allocate = allocate;
    desc.allocator.deallocate = deallocate;
    desc.diagnostics.report = report_ui;
    desc.files = ui_files_get_interface(game->files.context);
    return rkui_opengl_renderer_get_texture_interface(game->renderer, &desc.textures) == RKUI_OK &&
           rkui_context_create(&desc, &game->ui) == RKUI_OK &&
           rkui_document_load(game->ui, "ui/menu.html", 12, &screen) == RKUI_OK;
}

/* Gets each changed file. A library does nothing for a file that it does not use. With 0,
 * game_files_update tries again later, because an editor still has the file. */
static int load_again(void* user_data, const char* path, size_t path_length) {
    game* game = user_data;
    SDL_Log("changed: %.*s", (int)path_length, path);
    return rkui_file_changed(game->ui, path, path_length) != RKUI_ERROR_FILE_READ &&
           rkau_file_changed(game->audio, path, path_length) != RKAU_ERROR_FILE_READ;
}

static bool show_frame(game* game, float delta_time) {
    game_files_update(&game->files, SDL_GetTicksNS(), load_again, game);
    /* Here Rakit Audio asks the loading thread for the next parts of the music. */
    if (rkau_context_update(game->audio, delta_time) != RKAU_OK) {
        return false;
    }
    int width = 0;
    int height = 0;
    SDL_GetWindowSizeInPixels(game->window, &width, &height);
    rkui_viewport viewport = {0};
    viewport.struct_size = sizeof(viewport);
    viewport.width = (float)width;
    viewport.height = (float)height;
    rkui_draw_list draw_list = {0};
    draw_list.struct_size = sizeof(draw_list);
    return rkui_set_viewport(game->ui, &viewport) == RKUI_OK &&
           rkui_update(game->ui, delta_time) == RKUI_OK &&
           rkui_render(game->ui, &draw_list) == RKUI_OK &&
           rkui_opengl_renderer_upload(game->renderer, &draw_list) == RKUI_OK &&
           rkui_opengl_renderer_draw(game->renderer, (uint32_t)width, (uint32_t)height) ==
               RKUI_OK &&
           SDL_GL_SwapWindow(game->window);
}

static bool run(game* game) {
    Uint64 last_time = SDL_GetTicksNS();
    for (;;) {
        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            if (event.type == SDL_EVENT_QUIT) {
                return true;
            }
        }
        const Uint64 time = SDL_GetTicksNS();
        if (!show_frame(game, (float)(time - last_time) / (float)SDL_NS_PER_SECOND)) {
            return false;
        }
        last_time = time;
    }
}

/* The order is important: see "The end of the game" in the guide. */
static void close_game(game* game) {
    rkau_sdl3_device_close(game->device);
    rkui_context_destroy(game->ui);
    audio_files_stop(&game->loading);
    rkau_context_destroy(game->audio);
    game_files_close(&game->files);
    rkui_opengl_renderer_destroy(game->renderer);
    SDL_GL_DestroyContext(game->gl);
    SDL_DestroyWindow(game->window);
    SDL_Quit();
}

int main(int argc, char** argv) {
    (void)argc;
    (void)argv;
    static game game;
    const bool is_ok = SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO) && open_window(&game) &&
                       open_pack(&game) && start_music(&game) && load_screen(&game) && run(&game);
    if (!is_ok) {
        SDL_Log("the game stopped with an error: %s", SDL_GetError());
    }
    close_game(&game);
    return is_ok ? 0 : 1;
}
```

Build and run it:

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
build/my_screen
```

On Windows, use the "x64 Native Tools Command Prompt for VS", and tell CMake where SDL3
is. Write the path of the extracted folder in place of `C:/SDL3-3.4.20`:

```bat
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DSDL3_DIR=C:/SDL3-3.4.20/cmake
cmake --build build
build\my_screen
```

On Linux, set `SDL3_DIR` in the same way when CMake cannot find SDL3. It is the folder
with the file `SDL3Config.cmake`.

A window shows the title, and the music plays. While the program runs, make the folder
`build/data/ui`, copy `data/ui/menu.css` into it, change the color of `h1` in the copy,
and save it. The title changes, and the music goes on. Delete the copy, and the color
of the pack is back.

## How Rakit UI gets its files

[ui_files.c](../samples/screen_and_music/ui_files.c) gives Rakit UI two functions:
one calls `rkpk_file_load`, and the other one calls `rkpk_file_release`. Rakit UI then
loads `ui/menu.html` and all files that it names from the sources of the pack context.

Rakit UI puts the folder of the HTML or CSS file in front of a relative path, and it
keeps a `..` in it. Rakit Pack refuses such a path with `RKPK_ERROR_INVALID_PATH`. So
put the fonts and the images below the folder of the HTML and CSS files, as in this
project.

## How Rakit Audio gets its files

[audio_files.c](../samples/screen_and_music/audio_files.c) gives Rakit Audio two
interfaces:

- The file interface loads event files and short sounds, in the same way as for
  Rakit UI.
- The stream interface reads the parts of music. Its functions use `rkpk_file_open`,
  `rkpk_file_get_size`, `rkpk_file_read` and `rkpk_file_close`.

An open music file stays on its source. A new loose file has an effect only when Rakit
Audio opens the music again.

## The loading thread

A read from a slow disk can take longer than a frame. So the game thread does not read
the music itself:

```text
game thread                                loading thread
rkau_context_update
  read_stream: puts the read in a queue
               and returns at once   --->  take_read: waits for a read
next frames                                rkpk_file_read, with no lock held
rkau_context_update                  <---  rkau_stream_read_complete
  uses the part
```

The rules for such a thread:

- **Hold the lock only for the queue**, and not during `rkpk_file_read`. Rakit Pack
  needs no lock: many threads can read files of one context at the same time.
- **The buffer belongs to the loading thread** from `read_stream` until
  `rkau_stream_read_complete`. After that call, Rakit Audio can use the buffer and
  close the file, so the thread does not use them again.
- **Do not close a file while a thread reads it.** Rakit Audio closes a stream only
  when no read of it runs.
- **Complete each read**, also when it failed and when the game stops. If a read is not
  complete, `rkau_context_destroy` gives an error and does nothing.
- **Stop the thread before a change of the sources.** `rkpk_source_add`,
  `rkpk_source_remove` and `rkpk_context_destroy` run alone. A game that adds a pack
  while it runs waits until no thread uses the context.

On Windows, `SDL_PollEvent` does not return while the user moves the window or changes
its size. The game thread then asks for no new parts, and after some seconds the music
stops until the user releases the window. The function `show_frame_during_resize` in
[main.c](../samples/screen_and_music/main.c) of the sample shows how a game goes on
during that time.

`rkpk_file_read` makes no checksum test, because the checksum is for all bytes of a
file. To find damage in music, use `rakit-pack check`.

The same kind of thread can load full files, for example the next level. Call
`rkpk_file_load` on it, and give the pointer and the size to the game thread through a
queue with a lock. Any thread can call `rkpk_file_release`.

## The end of the game

`close_game` stops everything in this order:

1. Close the audio device. It calls Rakit Audio on its own thread.
2. Destroy the context of Rakit UI. It gives its files and textures back.
3. Stop the loading thread. It completes the reads that wait.
4. Destroy the context of Rakit Audio. It closes the music file.
5. Destroy the context of Rakit Pack, and then the watch.

`rkpk_context_destroy` gives `RKPK_ERROR_BUSY` when a file is still open. This shows
that an earlier step is missing.

## Make a release

`game_files_open` makes the watch and uses loose files, so it is for the development.
In a released game, leave out the watch and set `RKPK_SOURCE_NO_LOOSE_FILES`. See
[Make a release](getting-started.md#make-a-release).

## Next steps

- [The sample](../README.md#a-screen-and-music-from-one-pack) has more: a button that
  stops the music, sounds of the screen, and a count of late parts.
- [Getting started with Rakit UI](https://github.com/rakithq/rakit-ui/blob/main/docs/getting-started.md):
  bindings, input and events.
- [Getting started with Rakit Audio](https://github.com/rakithq/rakit-audio/blob/main/docs/getting-started.md)
  and its [threads](https://github.com/rakithq/rakit-audio/blob/main/docs/threads.md).
