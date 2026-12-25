<picture>
  <source media="(prefers-color-scheme: dark)" srcset="docs/images/logo/rakit-pack-wordmark-dark.svg">
  <img alt="Rakit Pack" src="docs/images/logo/rakit-pack-wordmark-light.svg" height="72">
</picture>

# Rakit Pack

Game files from packs and folders, by path.

Rakit Pack is a C++23 library with a stable C API. The game adds packs and
folders as sources, and asks for a file by its path. A pack is one file that
holds many game files. The free command-line tool `rakit-pack` makes the packs.

> **Status: 0.1.0.** The library loads files from packs and folders, reads parts of
> large ones, and lists the files below a path, from many threads. A watch reports
> changed files during development. Before 1.0, each minor version can break the API.
> See [CHANGELOG.md](CHANGELOG.md) for the changes in each release and
> [docs/specs/v0-1-0-files-from-packs.md](docs/specs/v0-1-0-files-from-packs.md) for
> 0.1.0.

## Documentation

- [Getting started](docs/getting-started.md): add the library to a CMake project,
  make a first pack, and load files from it. Then patches, files of the player,
  loose files during the development, and a release build.
- [A screen, music and a loading thread](docs/ui-and-audio.md): Rakit UI and Rakit
  Audio with their files from a pack.
- [Pack format](docs/pack-format.md): the bytes of a pack.
- [include/rakit_pack.h](include/rakit_pack.h) and
  [include/rakit_pack_desktop.h](include/rakit_pack_desktop.h): the full C API, with a
  comment on each function.
- [Decisions](docs/adr): the reasons for the design, one file for each decision.

## Load a file

```c
/* The file functions for Windows, Linux and macOS. */
rkpk_file_functions files = {0};
files.struct_size = sizeof(files);
rkpk_desktop_files_get_functions(&files);

rkpk_context_desc desc = {0};
desc.struct_size = sizeof(desc);
desc.version = RKPK_VERSION;
desc.allocator = my_allocator; /* the library gets all memory from it */
desc.files = &files;
rkpk_context* context = NULL;
rkpk_context_create(&desc, &context);

rkpk_source_desc folder = {0};
folder.struct_size = sizeof(folder);
folder.kind = RKPK_SOURCE_KIND_FOLDER;
folder.place = "game/data";
folder.place_length = strlen(folder.place);
rkpk_source source = 0;
rkpk_source_add(context, &folder, &source);

const void* data = NULL;
size_t size = 0;
if (rkpk_file_load(context, "text/hello.txt", 14, &data, &size) == RKPK_OK) {
    /* use the bytes */
    rkpk_file_release(context, data, size);
}
rkpk_context_destroy(context);
```

Each function gives a result code, and a missing file (`RKPK_ERROR_NOT_FOUND`)
is not the same as a file that cannot be read (`RKPK_ERROR_FILE_READ`). The
full program, with an allocator, is
[samples/show_file/main.c](samples/show_file/main.c):

```sh
build/debug/samples/show_file samples/show_file/data text/hello.txt
```

## Make a pack

```sh
build/debug/tool/rakit-pack make samples/show_file/data data.rkpk
build/debug/samples/show_file data.rkpk text/hello.txt
```

`make` takes all files below the folder. It shows what it ignores, for example
names that start with a dot. When a name does not work on all systems, it shows
all such names and makes no pack. An old pack stays until the new one is complete
and checked.

Three more commands examine a pack:

```console
$ rakit-pack list data.rkpk
55  level/first.txt
62  text/hello.txt
data.rkpk: 2 files, 117 bytes (the pack has 317 bytes)
$ rakit-pack check data.rkpk
data.rkpk: 2 files, no damage
$ rakit-pack extract data.rkpk out
out: 2 files, 117 bytes
```

`check` reads all bytes of the pack and names each damaged file. `extract` needs
a folder that is empty or not there. `make` of the extracted files gives the same
pack, byte for byte. The exit code of each command is 0 for success, 1 for a
problem with the files or the pack, and 2 for a wrong command line. Problems go
to the error output.

The game adds a pack in the same way as a folder, and the loads do not change:

```c
rkpk_source_desc pack = {0};
pack.struct_size = sizeof(pack);
pack.kind = RKPK_SOURCE_KIND_PACK;
pack.place = "game/base.rkpk";
pack.place_length = strlen(pack.place);
rkpk_source_add(context, &pack, &source);
```

A load compares the checksum of the file, and gives `RKPK_ERROR_CHECKSUM` for a
damaged one. The bytes of a pack are in
[docs/pack-format.md](docs/pack-format.md).

## More than one source

The last source that has a file wins. A patch is thus one more pack at the end:

```c
pack.place = "game/patch.rkpk";
pack.place_length = strlen(pack.place);
rkpk_source_add(context, &pack, &source);
```

A source can have a start path. With `player`, the file `a.txt` in the folder is
`player/a.txt` for the game, so files of the player cannot replace files of the
game by accident:

```c
folder.place = "mods";
folder.place_length = strlen(folder.place);
folder.start_path = "player";
folder.start_path_length = strlen(folder.start_path);
rkpk_source_add(context, &folder, &source);
```

A loose file in the folder of a pack wins over the pack. During development, put
a changed file next to the pack, for example `game/text/hello.txt` next to
`game/base.rkpk`, and the next load gives it. In a released game, turn this off
with `pack.flags = RKPK_SOURCE_NO_LOOSE_FILES`. The reasons for this order are in
[ADR 0009](docs/adr/0009-search-order-with-loose-files-first.md).

The sample shows this with more than one source and `--` before the paths:

```sh
build/debug/samples/show_file game/base.rkpk game/patch.rkpk -- text/hello.txt
```

## Read a part of a file

Music and large files do not have to be in memory. The game opens such a file and
reads parts of it, at any position:

```c
rkpk_file music = 0;
if (rkpk_file_open(context, "sound/music.ogg", 15, &music) == RKPK_OK) {
    uint64_t music_size = 0;
    rkpk_file_get_size(context, music, &music_size);
    unsigned char part[4096];
    size_t part_size = 0; /* smaller than the buffer at the end of the file */
    rkpk_file_read(context, music, 0, part, sizeof(part), &part_size);
    rkpk_file_close(context, music);
}
```

An open file stays on the source that the search found, so a new loose file
cannot change music in the middle. While a file is open, its source and the
context stay too: `rkpk_source_remove` and `rkpk_context_destroy` give
`RKPK_ERROR_BUSY`. A read makes no checksum test. `max_open_files` in
`rkpk_context_desc` is the largest number of open files, 64 by default.

## List files

The game does not have to know the names of its files. It lists all files below a
path, for example the missions or the scripts of a player:

```c
static rkpk_list_action add_mission(void* user_data, const char* path, size_t path_length) {
    /* path is, for example, "/missions/first.txt", with no terminating zero */
    return RKPK_LIST_CONTINUE; /* or RKPK_LIST_STOP */
}

rkpk_file_list(context, "missions", 8, add_mission, my_game);
```

The list has the files of all sources, each path one time and in the byte order of
the paths, so it is the same on each computer. A load takes each path as it is, and
the callback can load the files. The library collects the paths first, so an error
comes with no call. The reasons are in
[ADR 0011](docs/adr/0011-list-is-complete-before-its-first-call.md).

Loose files in the folder of a pack are in the list too. With `/` as the path, the
list thus also has the other files in that folder, for example the program and the
pack itself. Put the files of the game into subfolders, and list one of them. The
list does not go into a link to a folder.

## Load a changed file again

During development, the game can show a changed file at once. The desktop part has a
watch: the context tells it each place where it looks for a loose file or a file in a
folder, and a poll finds the files that changed.

```c
static void load_again(void* user_data, const char* path, size_t path_length) {
    /* path is the one that the game gave to the load */
}

rkpk_desktop_watch* watch = NULL;
rkpk_desktop_watch_create(&watch);
rkpk_desktop_watch_get_lookup(watch, &desc.lookup); /* before rkpk_context_create */

/* one time in each frame */
rkpk_desktop_watch_poll(watch, load_again, my_game);

/* at the end: first the context, then the watch */
rkpk_context_destroy(context);
rkpk_desktop_watch_destroy(watch);
```

A poll reports a file that changed, and also a new loose file that replaces a file
from a pack. It reports the path again when someone deletes the loose file. A file
counts as changed when it stays the same for 100 ms, because an editor can write a
file in more than one step. `load_again` can load the file directly, and other
threads can load at the same time. The watch does not report a new file that the game
never asked for.

A poll asks the operating system for the state of each recorded file. A released game
needs no watch. The sample shows a file again after each change, here for 60 seconds:

```sh
build/debug/samples/show_file --watch 60 data.rkpk -- text/hello.txt
```

## A screen and music from one pack

The sample [samples/screen_and_music](samples/screen_and_music/main.c) is a small music
player for Windows and Linux. Its HTML, CSS, fonts, image and sounds all come from one
pack: [Rakit UI](https://github.com/rakithq/rakit-ui) shows the screen, and
[Rakit Audio](https://github.com/rakithq/rakit-audio) plays the music.

![The music player of the sample](docs/images/screen-and-music.png)

It needs SDL3 3.4 or later (set `SDL3_DIR` or `SDL3_ROOT` when CMake does not find it),
and the build downloads the two libraries. So it is off by default:

```sh
cmake --preset screen-sample
cmake --build --preset screen-sample
build/screen-sample/samples/screen_and_music/screen_and_music
```

The build makes the pack `data/player.rkpk` in the folder of the program. Copy
`samples/screen_and_music/data/ui/player.css` to `data/ui/player.css` next to that pack,
change `--accent` in the copy, and save it: the screen changes while the music plays.
Delete the copy, and the file of the pack is back.

Three files are examples for your own game:

- [ui_files.c](samples/screen_and_music/ui_files.c) connects Rakit UI to a pack with two
  small functions.
- [audio_files.c](samples/screen_and_music/audio_files.c) connects Rakit Audio, with a
  loading thread that reads the parts of the music.
- [game_files.c](samples/screen_and_music/game_files.c) polls the watch, and tries again
  when an editor still has the changed file.

The licences of the files in the pack are in
[data/LICENSE.md](samples/screen_and_music/data/LICENSE.md).

## Threads

Many threads can load, release, open, read, close and list files of one context at
the same time, with no lock in the game. Two things are for the game to make sure:

- `rkpk_source_add`, `rkpk_source_remove` and `rkpk_context_destroy` run alone,
  while no other thread uses the context.
- No thread closes a file while another one uses it.

The allocator, the file functions and the lookup callback of the host must work from
many threads, too. The desktop file functions and the watch do. The reasons are in
[ADR 0010](docs/adr/0010-many-threads-with-one-context.md).

## The API

The API is in [include/rakit_pack.h](include/rakit_pack.h), and the file
functions and the watch for the desktop are in
[include/rakit_pack_desktop.h](include/rakit_pack_desktop.h). An engine can
give its own file functions. The words of the API are in
[GLOSSARY.md](GLOSSARY.md).

## Build

Needs CMake 3.28 or later, Ninja, and a C++23 compiler with `std::expected`
(MSVC 2022 17.3, GCC 13, Clang 19, Apple Clang 15, or later).

```sh
cmake --workflow --preset ci-sanitize     # Linux and macOS
cmake --workflow --preset ci-sanitize-msvc  # Windows, from a developer prompt
```

Other presets: `debug`, `release`, `sanitize`, `abi`, `screen-sample`, and `tsan` for the test of
many threads with ThreadSanitizer. Use `cmake --list-presets` to see all.

To run some test cases only, give a part of the name:

```sh
build/debug/tests/rakit_pack_capi_tests version
```

### Fuzz test

The tests give some thousand broken packs to the library. With Clang or MSVC, a
libFuzzer program does the same for as long as you want. CI runs it for 30
seconds:

```sh
CC=clang CXX=clang++ cmake -S . -B build/fuzz -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo \
  "-DRAKIT_SANITIZE=address;undefined" -DRAKIT_PACK_BUILD_FUZZER=ON
cmake --build build/fuzz --target rakit_pack_fuzzer
mkdir build/fuzz/corpus && cp tests/packs/*.rkpk build/fuzz/corpus
build/fuzz/tests/rakit_pack_fuzzer -max_total_time=600 -max_len=16384 build/fuzz/corpus
```

MSVC has only the address sanitizer: use `-DRAKIT_SANITIZE=address`.

### Build options

Rakit Pack has no build options yet. Build options change the compiled
library, but never the public header or the ABI
([docs/c-api-rules.md](docs/c-api-rules.md), section 10).
`rkpk_get_build_options()` gives the options of a compiled library. A build
with another build system can set them in a user config file:
[config/rakit_pack_config_example.h](config/rakit_pack_config_example.h)
tells how, and
[tests/foreign_build/CMakeLists.txt](tests/foreign_build/CMakeLists.txt)
shows such a build.

## Code style

Read [docs/coding-conventions.md](docs/coding-conventions.md). To check the
format and run clang-tidy with the same tool versions as CI:

```sh
python3 -m venv .venv
.venv/bin/pip install -r scripts/tools-requirements.txt
export PATH="$PWD/.venv/bin:$PATH"
scripts/check-format.sh
CC=clang CXX=clang++ cmake --preset ci-sanitize -B build/clang
cmake --build build/clang
scripts/run-clang-tidy.sh build/clang
```

## Benchmarks

The C API benchmarks, their numbers, and the CI compare with the base commit and the
last release are in [docs/benchmarks.md](docs/benchmarks.md).

## ABI check

```sh
sh scripts/abi-check.sh develop
sh scripts/abi-check.sh --options
```

It needs Linux, Python 3, and `abidiff` and `abidw` (package
`abigail-tools`). The second command checks that the build options do not
change the ABI. See [docs/c-api-rules.md](docs/c-api-rules.md), sections 9
and 10.

## Releases

Each release has a tag `vX.Y.Z` on `main`, and [CHANGELOG.md](CHANGELOG.md) tells what
changed. The steps to make a release are in [docs/releasing.md](docs/releasing.md).

## License

zlib. See [LICENSE](LICENSE).
