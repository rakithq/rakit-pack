# Getting started

Rakit Pack gives a game the bytes of its files by their paths. The files come
from packs and folders, and the code of the game does not know from which one.

This page starts with an empty folder. It adds Rakit Pack to a CMake project,
makes a first pack, and loads files from it. Then the same project gets a patch,
files of the player, loose files for the development, and a release build. The
page [A screen, music and a loading thread](ui-and-audio.md) connects a pack to
Rakit UI and Rakit Audio.

## What you need

- CMake 3.28 or later, Ninja and Git.
- A C++23 compiler with `std::expected`: MSVC 2022 17.3, GCC 13, Clang 19,
  Apple Clang 15, or later. The game itself can be in C: the API is C11.

Rakit Pack needs no other library.

## Make the project

Make a folder with these files:

```text
my_game/
  CMakeLists.txt
  main.c
  data/
    text/hello.txt
    text/rules.txt
```

The folder `data` has the files of the game. In a real game these are images,
sounds and levels. Here they are two short texts.

**data/text/hello.txt**

```text
Hello from the base pack.
```

**data/text/rules.txt**

```text
Do not feed the robots.
```

**CMakeLists.txt**

```cmake
cmake_minimum_required(VERSION 3.28)
project(my_game LANGUAGES C CXX)

include(FetchContent)
# Also build the tool rakit-pack, which makes the packs.
set(RAKIT_PACK_BUILD_TOOL ON)
FetchContent_Declare(rakit_pack
    GIT_REPOSITORY https://github.com/rakithq/rakit-pack.git
    GIT_TAG v0.1.0
    GIT_SHALLOW ON
    EXCLUDE_FROM_ALL)
FetchContent_MakeAvailable(rakit_pack)

add_executable(my_game main.c)
target_link_libraries(my_game PRIVATE rakit::pack rakit::pack_desktop)
# The static Rakit Pack libraries need the C++ standard library.
set_target_properties(my_game PROPERTIES LINKER_LANGUAGE CXX)

# Make the pack again when a file in data/ changes. The text file has the names of the
# files, so that the pack also changes after a delete.
set(base_pack "${CMAKE_CURRENT_BINARY_DIR}/game/base.rkpk")
file(GLOB_RECURSE data_files CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/data/*")
file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/data_files.txt" CONTENT "${data_files}")
add_custom_command(
    OUTPUT "${base_pack}"
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${CMAKE_CURRENT_BINARY_DIR}/game"
    COMMAND rakit_pack_tool make "${CMAKE_CURRENT_SOURCE_DIR}/data" "${base_pack}"
    DEPENDS ${data_files} "${CMAKE_CURRENT_BINARY_DIR}/data_files.txt"
    VERBATIM)
add_custom_target(base_pack ALL DEPENDS "${base_pack}")
```

Some points of this file:

- Keep `CXX` in `project()`: the library is C++, also when the game is C.
- The target of the tool is `rakit_pack_tool`, and its program is `rakit-pack`.
  The tool is off in a project that adds the library, so the file sets
  `RAKIT_PACK_BUILD_TOOL`.
- A copy of the repository in your own source tree works in the same way:
  replace the `FetchContent` lines with
  `add_subdirectory(rakit-pack EXCLUDE_FROM_ALL)`.
- `find_package(rakit_pack)` does not work yet. The install step copies the
  libraries, the headers and the tool, but no CMake package file.

The libraries are:

| Target | Header | What it does |
| --- | --- | --- |
| `rakit::pack` | `rakit_pack.h` | The library: sources, search, load, read and list. It calls no function of the operating system. |
| `rakit::pack_desktop` | `rakit_pack_desktop.h` | Optional helpers for Windows, Linux and macOS: the file functions, and the watch that reports changed files. |

## Load a file

The program makes a context, adds the pack as a source, and loads files by their
paths.

**main.c**

```c
/* Loads text files of the game by their paths, and shows them. */
#include "rakit_pack.h"
#include "rakit_pack_desktop.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* The library gets all of its memory from these two functions. malloc does not take an
 * alignment, so the start of the heap block is in front of the aligned block. */
static void* allocate(void* user_data, size_t size, size_t alignment, rkpk_memory_tag tag) {
    (void)user_data;
    (void)tag;
    if (size > SIZE_MAX - alignment - sizeof(void*)) {
        return NULL;
    }
    unsigned char* base = malloc(size + alignment + sizeof(void*));
    if (base == NULL) {
        return NULL;
    }
    const uintptr_t first = (uintptr_t)(base + sizeof(void*));
    const size_t step = (alignment - (first % alignment)) % alignment;
    unsigned char* memory = base + sizeof(void*) + step;
    memcpy(memory - sizeof(void*), &base, sizeof(void*));
    return memory;
}

static void deallocate(void* user_data, void* memory, size_t size, size_t alignment,
                       rkpk_memory_tag tag) {
    (void)user_data;
    (void)size;
    (void)alignment;
    (void)tag;
    void* base = NULL;
    memcpy(&base, (unsigned char*)memory - sizeof(void*), sizeof(void*));
    free(base);
}

/* Adds a pack or a folder at the end of the source list. */
static rkpk_result add_source(rkpk_context* context, rkpk_source_kind kind, const char* place,
                              const char* start_path, rkpk_source_flags flags) {
    rkpk_source_desc desc = {0};
    desc.struct_size = sizeof(desc);
    desc.kind = kind;
    desc.place = place;
    desc.place_length = strlen(place);
    desc.start_path = start_path;
    desc.start_path_length = strlen(start_path);
    desc.flags = flags;
    rkpk_source source = 0;
    return rkpk_source_add(context, &desc, &source);
}

/* Loads a file and shows its text. */
static void show_file(rkpk_context* context, const char* path, size_t path_length) {
    const void* data = NULL;
    size_t size = 0;
    const rkpk_result result = rkpk_file_load(context, path, path_length, &data, &size);
    if (result == RKPK_ERROR_NOT_FOUND) {
        printf("%.*s: there is no such file\n", (int)path_length, path);
    } else if (result != RKPK_OK) {
        printf("%.*s: error %d\n", (int)path_length, path, (int)result);
    } else {
        printf("%.*s: %.*s\n", (int)path_length, path, (int)size, (const char*)data);
        rkpk_file_release(context, data, size);
    }
    fflush(stdout);
}

int main(void) {
    rkpk_file_functions files = {0};
    files.struct_size = sizeof(files);
    rkpk_desktop_files_get_functions(&files);

    rkpk_context_desc desc = {0};
    desc.struct_size = sizeof(desc);
    desc.version = RKPK_VERSION;
    desc.allocator.allocate = allocate;
    desc.allocator.deallocate = deallocate;
    desc.files = &files;
    /* Mark 1: the watch. */

    rkpk_context* context = NULL;
    if (rkpk_context_create(&desc, &context) != RKPK_OK) {
        fprintf(stderr, "cannot make the context\n");
        return 1;
    }
    rkpk_result result = add_source(context, RKPK_SOURCE_KIND_PACK, "game/base.rkpk", "", 0);
    if (result != RKPK_OK) {
        fprintf(stderr, "cannot open game/base.rkpk: error %d\n", (int)result);
        rkpk_context_destroy(context);
        return 1;
    }
    /* Mark 2: more sources. */

    show_file(context, "text/hello.txt", strlen("text/hello.txt"));
    show_file(context, "text/rules.txt", strlen("text/rules.txt"));
    show_file(context, "text/secret.txt", strlen("text/secret.txt"));
    /* Mark 3: more work with files. */

    rkpk_context_destroy(context);
    /* Mark 4: the end of the watch. */
    return 0;
}
```

On Windows, run all commands of this page in the "x64 Native Tools Command Prompt for
VS". The normal "Developer Command Prompt for VS" makes a 32-bit build. The commands
are for a shell with `/` in the names of programs. In the command prompt, write
`my_game` in place of `./my_game`, and `\` in place of `/` in the names of programs,
for example `_deps\rakit_pack-build\tool\rakit-pack`. In PowerShell, write
`.\my_game`.

Build the project, and run the program in the folder `build`:

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
cd build
./my_game
```

The program shows the two texts from the pack:

```text
text/hello.txt: Hello from the base pack.

text/rules.txt: Do not feed the robots.

text/secret.txt: there is no such file
```

Some points of the program:

- Set all fields of a struct with a `struct_size` field to zero first. Then set
  `struct_size`, and `version` in `rkpk_context_desc`.
- A path is a name in the sources, for example `text/hello.txt`. It has `/`
  between its parts on all systems, and it cannot have `..`. A place is a name of
  the operating system, for example `game/base.rkpk`.
- The place in this program is relative to the working folder, so the program
  must run in `build`. A real game puts the folder of its program in front.
- All texts of the API have a length and need no zero at the end. The bytes of a
  loaded file have no zero at the end either.
- `RKPK_ERROR_NOT_FOUND` tells that no source has the file. `RKPK_ERROR_FILE_READ`
  tells that the file is there, but that the program cannot read it. For a file
  in a pack, `RKPK_ERROR_CHECKSUM` tells that its bytes are damaged.
- The bytes of a loaded file stay valid until `rkpk_file_release`, also when the
  game removes the source. Release them before `rkpk_context_destroy`.

For music and other large files, `rkpk_file_open` and `rkpk_file_read` read parts
of a file. The page [A screen, music and a loading thread](ui-and-audio.md) uses
them.

## Look into a pack

The build made the pack with the tool. The tool can also show the files of a pack
and check it. Go on in the folder `build`:

```console
$ _deps/rakit_pack-build/tool/rakit-pack list game/base.rkpk
26  text/hello.txt
24  text/rules.txt
game/base.rkpk: 2 files, 50 bytes (the pack has 316 bytes)
$ _deps/rakit_pack-build/tool/rakit-pack check game/base.rkpk
game/base.rkpk: 2 files, no damage
```

When an editor saves the texts with Windows line ends, `list` shows 27, 25 and 52
bytes.

- `make` takes all files below a folder. It ignores and shows names that start
  with a dot, names that end with `.rkpk`, and links to folders.
- `make` refuses names that do not work on all systems, for example two names
  that are different only in uppercase and lowercase letters. It shows all of
  them, and makes no pack.
- The same files give the same pack, byte for byte.
- The exit code is 0 for success, 1 for a problem with the files or the pack, and
  2 for a wrong command line. So a build stops at a problem.

`extract` puts the files of a pack back into a folder. See
[Make a pack](../README.md#make-a-pack).

## Add a patch

The last source that has a file wins. So a patch is one more pack, with only the
changed files, and the old pack does not change.

Make a folder `patch` next to `data`, with this file:

**patch/text/hello.txt**

```text
Hello from the patch.
```

Put these lines into `main.c` at mark 2:

```c
    /* A game with no patch does not have this pack. */
    result = add_source(context, RKPK_SOURCE_KIND_PACK, "game/patch.rkpk", "", 0);
    if (result != RKPK_OK && result != RKPK_ERROR_NOT_FOUND) {
        fprintf(stderr, "cannot open game/patch.rkpk: error %d\n", (int)result);
    }
```

In the folder `build`, make the patch, build the program again, and run it:

```sh
_deps/rakit_pack-build/tool/rakit-pack make ../patch game/patch.rkpk
cmake --build .
./my_game
```

The tool shows `game/patch.rkpk: 1 file, 190 bytes`, and the program shows the new
text:

```text
text/hello.txt: Hello from the patch.

text/rules.txt: Do not feed the robots.

text/secret.txt: there is no such file
```

`text/rules.txt` still comes from the base pack. A patch can replace and add
files, but it cannot delete a file of an earlier pack.

## Add files of the player

A game can also read files that a player makes, for example missions or scripts.
Give their folder a start path. All files of the folder are then below this path,
so a file of the player cannot replace a file of the game.

Put these lines into `main.c` at mark 2, after the patch:

```c
    /* The file mods/a.txt has the path player/a.txt. */
    add_source(context, RKPK_SOURCE_KIND_FOLDER, "mods", "player/", 0);
```

The game does not know the names of these files, so it lists them. Put this
function above `main`:

```c
static rkpk_list_action show_listed_file(void* user_data, const char* path, size_t path_length) {
    show_file(user_data, path, path_length);
    return RKPK_LIST_CONTINUE;
}
```

Put this line at mark 3:

```c
    rkpk_file_list(context, "player", strlen("player"), show_listed_file, context);
```

Make the folder `mods` in the folder `build`, with two files:

**build/mods/mission.txt**

```text
Find the red key.
```

**build/mods/text/hello.txt**

```text
Hello from the player.
```

Build the program again and run it:

```sh
cmake --build .
./my_game
```

```text
text/hello.txt: Hello from the patch.

text/rules.txt: Do not feed the robots.

text/secret.txt: there is no such file
/player/mission.txt: Find the red key.

/player/text/hello.txt: Hello from the player.
```

The second file of the player did not replace `text/hello.txt` of the game.

- A folder that does not exist is no error. It has no files.
- List a subfolder, and not `/`. The folder of a pack also counts for its loose
  files (see the next part), so a list of `/` can show the packs, and also the
  program and other files next to them.
- The list has each path one time, in the byte order of the paths, so it is the
  same on each computer.

## Change files during the development

### Turn the development parts on and off

The parts below are only for the development. A CMake option turns their code on and
off. Put these lines at the end of `CMakeLists.txt`:

```cmake
option(GAME_LOOSE_FILES "Use loose files and the watch, for the development" ON)
if(GAME_LOOSE_FILES)
    target_compile_definitions(my_game PRIVATE GAME_LOOSE_FILES)
endif()
```

### Change one file

A loose file is a normal file in the folder of a pack. It wins over the pack. So a
developer can change one file and does not have to make a new pack.

The pack is `game/base.rkpk`, so the loose file for `text/rules.txt` is
`game/text/rules.txt`:

**build/game/text/rules.txt**

```text
Feed the robots at noon.
```

Run the program again, with no build. It shows the new text:

```sh
./my_game
```

### Use the folder `data`

A folder source works in the same way. During the development, a game can add its
folder `data` at mark 2, after all other sources. Then each saved file there counts
at the next load, and wins over all packs, also over the patch:

```c
#ifdef GAME_LOOSE_FILES
    add_source(context, RKPK_SOURCE_KIND_FOLDER, "../data", "", 0);
#endif
```

Keep the `#ifdef`: a release must not read this folder. This part is optional, and the
next parts of this page do not have it.

### See a change at once

The watch of the desktop part tells the game which file changed. It needs one call
in each frame. Put this code above `main`:

```c
#ifdef GAME_LOOSE_FILES
#ifdef _WIN32
#include <windows.h>
#else
#include <time.h>
#endif

/* The watch calls this for each changed file, with the path from the load. */
static void show_changed_file(void* user_data, const char* path, size_t path_length) {
    printf("changed: ");
    show_file(user_data, path, path_length);
}

/* Stands for the frames of a game, with a poll in each frame. This takes about a minute,
 * and longer on Windows, because Sleep often waits longer. */
static void run_frames(rkpk_desktop_watch* watch, rkpk_context* context) {
    for (int frame = 0; frame < 60 * 60; ++frame) {
        rkpk_desktop_watch_poll(watch, show_changed_file, context);
#ifdef _WIN32
        Sleep(16);
#else
        const struct timespec frame_time = {0, 16 * 1000 * 1000};
        nanosleep(&frame_time, NULL);
#endif
    }
}
#endif
```

The context tells the watch each place where it looks for a loose file. Put these
lines at mark 1, before `rkpk_context_create`:

```c
#ifdef GAME_LOOSE_FILES
    rkpk_desktop_watch* watch = NULL;
    if (rkpk_desktop_watch_create(&watch) != RKPK_OK) {
        fprintf(stderr, "cannot make the watch\n");
        return 1;
    }
    rkpk_desktop_watch_get_lookup(watch, &desc.lookup);
#endif
```

Put these lines at mark 3, after the list:

```c
#ifdef GAME_LOOSE_FILES
    run_frames(watch, context);
#endif
```

Put these lines at mark 4. The context calls the watch, so the watch goes after
the context:

```c
#ifdef GAME_LOOSE_FILES
    rkpk_desktop_watch_destroy(watch);
#endif
```

Build the program and run it. While it runs, change
`build/game/text/rules.txt` in an editor and save it, for example with the text
`Feed the robots at night.`. Then delete the file:

```sh
cmake --build .
./my_game
```

The program shows the new text, and after the delete the text of the pack:

```text
changed: text/rules.txt: Feed the robots at night.

changed: text/rules.txt: Do not feed the robots.
```

What the watch does, and what it does not do:

- It reports each path that the game loaded or opened, exactly as the game gave
  it. It also reports a new loose file that replaces a file of a pack. It does not
  report a file that the game never asked for.
- It reports a change one time, and only after the file stayed the same for 100 ms.
- After a report, a load can still give `RKPK_ERROR_FILE_READ`, because an editor
  can keep the file locked. The end of the lock is no change, so there is no second
  report. The game must try the load again in a later frame. The function
  `game_files_update` in
  [game_files.c](../samples/screen_and_music/game_files.c) does this.
- It compares the size and the time of a file. A change that keeps both gives no
  report.
- It keeps its records until `rkpk_desktop_watch_destroy`, also after the game
  removes a source. Each poll asks the operating system for the state of each
  recorded file. With thousands of files, poll less often, for example ten times
  in a second.
- It does not see a new pack. Stop the game before you make its pack again.

## Make a release

A released game gets its own files only from its packs. The flag
`RKPK_SOURCE_NO_LOOSE_FILES` turns the loose files of a pack off. Put these lines into
`main.c`, below the includes:

```c
/* A released game does not use loose files next to its packs. */
#ifdef GAME_LOOSE_FILES
#define PACK_FLAGS 0
#else
#define PACK_FLAGS RKPK_SOURCE_NO_LOOSE_FILES
#endif
```

Then give `PACK_FLAGS` in place of the last `0` to the two packs:

```c
    rkpk_result result = add_source(context, RKPK_SOURCE_KIND_PACK, "game/base.rkpk", "", PACK_FLAGS);
```

```c
    result = add_source(context, RKPK_SOURCE_KIND_PACK, "game/patch.rkpk", "", PACK_FLAGS);
```

In the folder `my_game`, make a second build with the option off:

```sh
cmake -S . -B release -G Ninja -DCMAKE_BUILD_TYPE=Release -DGAME_LOOSE_FILES=OFF
cmake --build release
cd release
./my_game
```

This program has no watch and no folder `data`, and a file
`release/game/text/rules.txt` changes nothing.
The build makes only the base pack in `release/game`. Make the patch there with the
tool, as before. Ship the program and the folder `game` with the packs, and not the
folder `data`.

Before each release:

- **Test the game with packs only.** In a pack, uppercase and lowercase letters are
  different. Windows also finds a loose file with other letters. So a load of
  `Text/Hello.txt` can work with loose files on Windows, and give
  `RKPK_ERROR_NOT_FOUND` with the pack.
- **Check the packs** with `rakit-pack check` after a copy or an upload. A load also
  compares the checksum of the file. The flag `RKPK_SOURCE_NO_CHECKSUM` turns this
  off for a pack. [Benchmarks](benchmarks.md) has the time that it takes.
- **Do not use the checksums as a protection.** They find damage. They do not stop a
  person who changes a pack on purpose, because that person can also write a new
  checksum.

## Threads

Many threads can load, open, read and list files of one context at the same time,
with no lock in the game. Three rules are for the game:

- `rkpk_source_add`, `rkpk_source_remove` and `rkpk_context_destroy` run alone. No
  other thread uses the context during these calls.
- No thread closes a file while another one uses it.
- The allocator, the file functions and the lookup callback must work from many
  threads. `malloc`, the file functions of `rakit::pack_desktop` and its watch do.

## Next steps

- [A screen, music and a loading thread](ui-and-audio.md): Rakit UI and Rakit Audio
  with their files from a pack.
- [rakit_pack.h](../include/rakit_pack.h) and
  [rakit_pack_desktop.h](../include/rakit_pack_desktop.h): the full C API, with a
  comment on each function.
- [Pack format](pack-format.md): the bytes of a pack.
- [Decisions](adr): the reasons for the design, one file for each decision.
- [GLOSSARY.md](../GLOSSARY.md): the words of the API.
