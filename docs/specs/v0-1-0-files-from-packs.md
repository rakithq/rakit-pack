# Spec: Rakit Pack 0.1.0: files from packs

Status: ready

## Problem Statement

A developer who writes a C++ game or engine must ship many small files: screens, styles, fonts, images, sounds, level data and text. The options today do not fit well:

- Thousands of loose files are slow to copy and install, and easy to change by accident.
- PhysicsFS reads packs and folders in a search order, but it keeps one state for the full program. A library or an engine with more than one context cannot use it cleanly.
- An own pack reader is not large, but it must be safe with broken files, fast with many threads, and easy to use during development. Each team writes this again.

During development, the same developer wants loose files: change a file, save it, and see the result at once. The game code must not know which of the two it uses.

## Solution

Rakit Pack 0.1.0 is a small C++23 library with a stable C API. The game adds sources to a context: packs and folders, in an order. Then it asks for a file by its path and gets the bytes. The last source wins, and a loose file in the folder of a pack wins over the pack.

The free command-line tool `rakit-pack` makes a pack from a folder, and lists, extracts and checks packs. An optional desktop part gives the file functions of the operating system, and a watch that reports changed loose files.

The proof is a sample program: a Rakit UI screen and music that both come from one pack. A loading thread of the sample reads the music. When the user saves a loose file next to the pack, the screen changes while the sample runs. Only the sample uses Rakit UI and Rakit Audio; the library does not.

## User Stories

### Game developer: sources

1. As a game developer, I want to add a pack to a context, so that my game gets its files from one file.
2. As a game developer, I want to add a folder to a context, so that I can work with no packs during development.
3. As a game developer, I want to add more than one source in an order, so that a later source replaces files of an earlier one.
4. As a game developer, I want to ship a patch as one more pack at the end of the list, so that the old pack does not change.
5. As a game developer, I want a start path for a source, for example `player/`, so that files of the player cannot replace files of the game by accident.
6. As a game developer, I want to remove a source, so that I can unload one part of the game before I load the next part.
7. As a game developer, I want an error when I remove a source that has an open file, so that a read never uses a closed pack.

### Game developer: files

8. As a game developer, I want to load all bytes of a file by its path, so that I can give them to a decoder or a parser.
9. As a game developer, I want to give the memory of a loaded file back when I choose, so that I control memory use.
10. As a game developer, I want to open a file and read parts of it at any position, so that I can stream music and read large files in pieces.
11. As a game developer, I want the size of an open file, so that I can plan the reads.
12. As a game developer, I want an open file to stay on its source until I close it, so that a new loose file cannot change music in the middle.
13. As a game developer, I want to list all files below a path, from all sources and one time for each path, so that I can find missions and player scripts.
14. As a game developer, I want the list in a fixed order, so that the game does the same on each computer.
15. As a game developer, I want "not found" to be a different error from "cannot read", so that I can use a default for a missing file and still see a real problem.

### Game developer: development

16. As a game developer, I want a loose file in the folder of a pack to win over the pack, so that I can change one file with no new pack.
17. As a game developer, I want to turn the loose file rule off for a pack, so that my released game uses only its packs.
18. As a game developer, I want the path of each changed loose file, so that I can load it again in the library that uses it.
19. As a game developer, I want a report also when a new loose file replaces a file from a pack, and when I delete it again, so that the game always shows the correct file.
20. As a game developer, I want the changed path exactly as I gave it at the load, so that I can give it to a library that compares paths.
21. As a game developer, I want clear path rules that are the same on Windows and Linux, so that a pack works on both.

### Game developer: packs

22. As a game developer, I want a tool that makes a pack from a folder, so that I can add this step to my build.
23. As a game developer, I want the same folder to give the same pack, byte for byte, so that a build can be checked and a store sees no change.
24. As a game developer, I want the tool to refuse a name that does not work on all systems, and to tell me which one, so that I find the problem before the release.
25. As a game developer, I want the tool to show the files that it ignored, so that I see a missing file at once.
26. As a game developer, I want to list the files of a pack with their sizes, so that I know what makes it large.
27. As a game developer, I want to extract a pack into a folder, so that I can examine it.
28. As a game developer, I want to check a full pack, so that I know that a copy or a download is not damaged.
29. As a game developer, I want exit codes from the tool, so that a build script stops at a problem.
30. As a game developer, I want a stop in the middle of the tool to keep the old pack, so that I never ship half a pack.

### Engine developer: integration

31. As an engine developer, I want a context with a description struct, so that I control all settings in one place.
32. As an engine developer, I want no global state, so that I can make more than one context.
33. As an engine developer, I want to give my own allocator, so that the library uses my memory system.
34. As an engine developer, I want to give my own file functions, so that the library works on a platform that it does not know.
35. As an engine developer, I want ready-made file functions for the desktop, so that I can start in minutes.
36. As an engine developer, I want to load, read and list from many threads at the same time, so that my job system can load in the background.
37. As an engine developer, I want the library to make no threads, so that I control the CPU.
38. As an engine developer, I want to connect Rakit UI to a pack with two small functions, so that its HTML, CSS, images and fonts come from the pack.
39. As an engine developer, I want to connect Rakit Audio to a pack, also for streams, so that its events and sounds come from the pack.
40. As an engine developer, I want a guide that shows a loading thread, so that I do not make a mistake with threads.
41. As an engine developer, I want a C API with opaque types, handles, POD structs with a size field and a version check, so that my code keeps working with new library versions.
42. As an engine developer, I want each function that can fail to return a result code, so that I can handle errors with no exceptions.

### Engine developer: safety and speed

43. As an engine developer, I want a broken pack to give an error, so that a damaged download never crashes the game.
44. As an engine developer, I want a checksum test for each fully loaded file, so that I find damage before a decoder gets the bytes.
45. As an engine developer, I want to turn the checksum test off for a source, so that I can save the time when I trust the disk.
46. As an engine developer, I want a clear error for a pack of a newer format, so that I know that the library is too old.
47. As an engine developer, I want a pack with 10,000 files to open in less than 5 ms, so that the start of the game stays fast.
48. As an engine developer, I want a search in a pack to make no allocation, so that a load costs only the memory of the file.

### Library maintainer

49. As a maintainer, I want the format written down byte by byte, so that other tools can read and write packs.
50. As a maintainer, I want a stored pack in the tests, so that the format cannot change by accident.
51. As a maintainer, I want fuzz tests and thread tests in CI, so that broken packs and many threads stay safe.
52. As a maintainer, I want the ABI check, the benchmarks and the family files check of the template in CI, so that I do not break users by mistake.

## Implementation Decisions

- **Language and build:** C++23 and CMake with presets, made from `rakithq/rakit-template` with `init-library.sh pack rkpk Pack`. The build has exceptions and RTTI off. The family files stay the same as in the template.
- **Repository:** `rakithq/rakit-pack`, zlib licence. The color of its logo is rose, `#F43F5E`. The library and the tool have no third-party code and share no code with other Rakit libraries. Only the sample uses Rakit UI and Rakit Audio, at released versions.
- **Platforms:** Windows and Linux. CI also builds and tests on macOS, as the template does.

### Modules

- **Core** (`rakit::pack`): context, source list, path rules, search, load, read and list. It makes no calls to the operating system.
- **Pack reader:** turns the header and the file list of a pack into a checked, read-only list, and finds a path in it.
- **Pack writer:** turns a sorted list of files into the bytes of a pack. Only the tool uses it. It is not in the C API.
- **C API** (header `rakit_pack.h`, prefix `rkpk_`): the stable contract.
- **Desktop part** (optional, header `rakit_pack_desktop.h`): the file functions for the operating system, and the watch. It is the only part of the library that calls the operating system.
- **Tool:** the program `rakit-pack`. It uses the pack writer and the pack reader directly, because `check` needs the positions of the files, which the C API does not give.
- **Sample:** the screen and the music from a pack.

### Paths

- A path is UTF-8, has `/` between its parts, and has 1 to 1,024 bytes after the optional `/` at the start. `/sound/step.wav` and `sound/step.wav` are the same file.
- The library refuses an empty part, `.`, `..`, `\`, `:`, a zero byte and text that is not valid UTF-8. The result is `RKPK_ERROR_INVALID_PATH`. Thus a path cannot name a file outside its source. A link that a user put into a folder is followed at a load.
- The library compares paths byte by byte. Uppercase and lowercase letters are different in a pack. For a loose file, the operating system decides, and Windows finds it with other letters too. The guide tells the developer to test with packs before a release.
- A start path follows the same rules, but it can also have a `/` at its end, and it can be empty. `player`, `player/` and `/player/` are the same start path.
- A place is a path for the host file functions, for example `game/base.rkpk`. It has 1 to 4,096 bytes, and the path rules do not apply to it.

### Sources and search

- The description of a source has: its kind (pack or folder), its place, its start path and its flags.
- Two flags apply to a pack: `RKPK_SOURCE_NO_LOOSE_FILES` turns the loose file rule off, and `RKPK_SOURCE_NO_CHECKSUM` turns the checksum test at a load off.
- A new source goes to the end of the list. There is no function that changes the order.
- The search starts at the last source. A source takes part when the first parts of the path are the parts of its start path: `player` is a start path of `player/a.txt`, but not of `player2/a.txt`. The search removes these parts and looks for the rest in the source. For a pack with the loose file rule, it first tries the folder that contains the pack, and then the pack. The first file wins.
- The folder of a pack is the part of its place before the last `/` or `\`. A pack with neither is in the working folder.
- When more than one pack is in one folder with the same start path, the search tries the loose file one time, for the later source. Two packs are in one folder when the text of the folder is the same, byte for byte.
- Only "not found" continues the search. Any other error of the host file functions, for example a loose file with no read permission, stops the search and is the result of the call. A folder at the path counts as "not found".

### C API contract

The owner is the C API module. The ABI check in CI and the C API tests check it.

- `rkpk_context*` is opaque. Sources and open files are 64-bit handles with a generation count. An old handle gives `RKPK_ERROR_INVALID_HANDLE`.
- Functions, with exact arguments settled in the header: `rkpk_context_create`, `rkpk_context_destroy`, `rkpk_source_add`, `rkpk_source_remove`, `rkpk_file_load`, `rkpk_file_release`, `rkpk_file_open`, `rkpk_file_get_size`, `rkpk_file_read`, `rkpk_file_close`, `rkpk_file_list`, `rkpk_get_version` and `rkpk_get_build_options`.
- The context description has: the size and version fields, the allocator, the host file functions, an optional lookup callback for the watch, and the maximum number of open files (0 means 64). The context makes its table of open files at the start. When the table is full, `rkpk_file_open` gives `RKPK_ERROR_TOO_MANY_OPEN_FILES`.
- `rkpk_file_load` gives a pointer and a size. The memory comes from the host allocator in one allocation, aligned to 64 bytes. An empty file gives a null pointer and size 0, with `RKPK_OK`. `rkpk_file_release` accepts both. Loaded bytes stay valid after the game removes the source.
- An open file stays on the source that the search found at `rkpk_file_open`, until the game closes it. A new loose file has an effect only at the next open.
- `rkpk_file_read` reads at a position into memory of the host, and gives the number of bytes. At the end of the file, this number is smaller than the asked number, and it can be 0.
- `rkpk_file_list` calls a host callback for each file below a path, in the byte order of the paths. Each path starts with `/`, so that the game can load it directly. For this function, the path can have a `/` at its end, and an empty path or `/` means all files. The callback can stop the list, and it can load files. The result is `RKPK_OK` also when the callback stops the list, when there is no such folder, and when there are no files. The list leaves out names that break the path rules, files whose full path with the start path is too long, and the contents of links to folders.
- A list also gives the loose files in the folder of a pack. With `/` as the path, this can include other files of the game folder, for example the program. The guide tells the developer to list a subfolder.
- Result codes: `RKPK_OK`, `RKPK_ERROR_INVALID_ARGUMENT`, `RKPK_ERROR_INVALID_STRUCT_SIZE`, `RKPK_ERROR_VERSION_MISMATCH`, `RKPK_ERROR_OUT_OF_MEMORY`, `RKPK_ERROR_INVALID_PATH`, `RKPK_ERROR_NOT_FOUND`, `RKPK_ERROR_FILE_READ`, `RKPK_ERROR_INVALID_PACK`, `RKPK_ERROR_UNSUPPORTED_PACK`, `RKPK_ERROR_CHECKSUM`, `RKPK_ERROR_INVALID_HANDLE`, `RKPK_ERROR_TOO_MANY_OPEN_FILES` and `RKPK_ERROR_BUSY`.
- `rkpk_source_remove` and `rkpk_context_destroy` give `RKPK_ERROR_BUSY` while a file of the source or context is open, and change nothing.

### Host file functions

- One struct with these callbacks: open a file and give its size, read at a position, close, and list the files below a folder. The open callback has separate results for "not found" and other errors, and the list callback too, for "no such folder".
- The list callback gives the files in the subfolders too, in any order and with no check of the path rules, and it does not go into links to folders. The library sorts the paths and leaves out the ones that break the rules.
- The library opens a pack one time and keeps it open. More than one thread can read from the same open file at the same time, so a read has a position and there is no shared read position.
- The library calls these functions only during a call of the host, on the thread of that call.

### Threads

- The library makes no threads.
- **From many threads at the same time:** `rkpk_file_load`, `rkpk_file_release`, `rkpk_file_open`, `rkpk_file_get_size`, `rkpk_file_read`, `rkpk_file_close` and `rkpk_file_list`. The game must not close an open file while another thread uses it.
- **Alone:** `rkpk_source_add`, `rkpk_source_remove` and `rkpk_context_destroy`. No other thread uses the context during the call.
- The allocator, the file functions and the lookup callback of the host must work from many threads at the same time.
- This changes rule 7.3 of the C API rules in this repository, with an ADR. The source list is read-only during a search. The table of open files uses `<atomic>` (lock-free types only). There is no count of open files for each source: `rkpk_source_remove` runs alone, so it looks through the table. This adds one header to section 3.2 of the coding conventions, in the same ADR.

### Pack format, version 1

The owner is the format document `docs/pack-format.md`, which starts from these tables. The pack writer and the pack reader are checked against it with stored packs. All numbers are little-endian and have no sign.

The header has 64 bytes:

| Position | Size | Contents |
| --- | --- | --- |
| 0 | 4 | The mark `RKPK` |
| 4 | 4 | Format version: 1 |
| 8 | 8 | Position of the file list |
| 16 | 8 | Size of the file list, in bytes |
| 24 | 4 | Number of files |
| 28 | 4 | Reserved: 0 |
| 32 | 8 | Checksum of the file list |
| 40 | 16 | Reserved: 0 |
| 56 | 8 | Checksum of the bytes 0 to 55 |

The bytes of the files follow, in the order of the paths. The writer puts each file at the next multiple of 64 after the end of the file before it, and the bytes between two files are 0. The files are the same bytes as in the folder, with no compression.

The file list is the last part of the pack, and it starts at the next multiple of 64. It has one entry of 48 bytes for each file, and then the bytes of all paths:

| Position | Size | Contents |
| --- | --- | --- |
| 0 | 8 | Position of the file in the pack |
| 8 | 8 | Size in the pack |
| 16 | 8 | Full size, after decompression. With compression 0, it is the same as the size in the pack |
| 24 | 8 | Checksum of the bytes in the pack |
| 32 | 4 | Position of the path in the path bytes |
| 36 | 2 | Length of the path, in bytes |
| 38 | 2 | Compression: 0 = none |
| 40 | 8 | Reserved: 0 |

- A path in the list has no `/` at the start. The entries are in the byte order of the paths, and each path occurs one time. The path bytes are in the order of the entries, with no bytes between two paths and no bytes after the last one.
- The checksum is XXH64 with seed 0. The library has its own code for it, written from the public specification of xxHash and checked with its public test values.
- A pack has no dates, no computer names and no name of its folder.
- Before version 1.0, a new version of the library can need a new format version, and then new packs. From 1.0, the library reads all format versions of the releases since 1.0.

### Checks

- `rkpk_source_add` reads the header and the file list of a pack. It compares the size of the list with the size of the file before it asks for memory. It refuses the pack when a checksum is wrong, a reserved field is not 0, a position is not a multiple of 64, a file starts before the end of the file before it or ends after the start of the file list, the two sizes of a file with no compression are different, the path bytes are not as the format says, a path breaks the path rules, the paths are not in order, or the pack does not end at the end of the file list. The result is `RKPK_ERROR_INVALID_PACK`.
- An unknown format version or compression gives `RKPK_ERROR_UNSUPPORTED_PACK`. The check of the format version comes directly after the check of the mark, because a newer format can have another header.
- `rkpk_file_load` compares the checksum of a file from a pack, and gives `RKPK_ERROR_CHECKSUM` and no bytes when it is wrong. `rkpk_file_read` makes no checksum test. Loose files have no checksum.
- The checksums find damage. They do not stop a person who changes a pack on purpose, and the guide says so.

### Watch

- The context description has an optional lookup callback. The library calls it before each search for a loose file or a file in a folder source, with the path that the game gave and the place that the library tries.
- The desktop part has a watch that gives this callback. It records each pair of path and place, also when no file is there. The shared watch list keeps one text for each record, so the watch joins the two with a zero byte between them, and its own function for the file state takes the place from this text. A poll, one time in each frame, gives the game the path of each file that changed, appeared or disappeared, exactly as the game gave the path at the load.
- A lock protects the watch list, because many threads can load. The poll first collects the changed paths, then releases the lock, and then gives the paths to the game, so that the game can load a file again during the poll. A file counts as changed when it stays the same for 100 ms.
- The watch does not report a new file that the game never asked for. After a change, the game can list the folder again.

### Tool

- `rakit-pack make <folder> <pack>`, `rakit-pack list <pack>`, `rakit-pack extract <pack> <folder>` and `rakit-pack check <pack>`.
- `make` takes all files below the folder. It ignores names that start with a dot, names that end with `.rkpk`, and links to folders, and it shows them. It refuses a path that breaks the path rules, and two paths that differ only in uppercase and lowercase ASCII letters. It also refuses names that Windows cannot use: names with a control character or one of `<`, `>`, `"`, `|`, `?` and `*`, names that end with a dot or a space, and device names such as `con` and `aux`. It shows all such problems, and then makes no pack.
- `make` writes a temporary file in the folder of the pack, checks it, and then puts it in the place of the old pack.
- `list` shows the path and the size of each file, and the sum.
- `extract` needs a folder that is empty or does not exist, so that it cannot replace a file.
- `check` does all checks of the library, compares the checksum of each file, and makes sure that the bytes between the files are 0. It names each damaged file.
- The exit code is 0 for success, 1 for a problem with the files or the pack, and 2 for a wrong command line. Problems go to the error output.

### Sample and guide

- The sample shows a Rakit UI screen on Windows and Linux. The build makes its pack with `rakit-pack`. All HTML, CSS, fonts and images come from the pack, and music streams from it through a loading thread of the sample.
- The sample has the connecting functions for Rakit UI and Rakit Audio. The guide explains them, and also the loading thread, patches, player files, development with loose files, and the switch to packs for a release.
- The files of the sample are own work or have a CC0 or OFL licence, with a list next to them.

## Testing Decisions

- **What a good test is:** a test checks behavior that a user of the C API, of a module or of the tool can see: bytes, sizes, result codes, order, output and exit codes. It does not check internal data structures.
- **Main seam: the C API**, with host file functions that keep all files in memory and an allocator that counts. All search, load, read, list, handle and error behavior is tested here.
- **Module seams**, for small and fast tests: the pack reader (bytes in, list or error out), the pack writer (files in, bytes out) and the path rules (text in, accepted or refused).
- **Tool seam:** the program `rakit-pack`, with real folders, its output and its exit codes.
- **Checks:**
  - Search: each rule of "Sources and search", with packs, folders, start paths and their part limits, flags, and more than one pack in one folder.
  - Errors: a loose file that cannot be read stops the search; a failed allocation or read leaves no memory and no open file.
  - Format: the writer gives the stored pack byte for byte, and the reader reads each stored pack of an older release.
  - Broken packs: one test for each check of "Checks", and a fuzz test that opens, lists, loads and reads changed packs, with sanitizers.
  - XXH64: the public test values.
  - Threads: many threads load, read, open, close and list at the same time, with ThreadSanitizer.
  - Memory: a search makes no allocation, also for loose files, a load makes one, and a destroyed context leaves none. The heap check of the template shows that the core uses only the host allocator.
  - Watch: fake file states and fake times for a changed, a new and a deleted file, and two names for one file.
  - Desktop file functions: a temporary folder, a name with letters that are not ASCII, and reads at a position from many threads.
  - Tool: the same folder gives the same pack on Windows and Linux; a pack that is extracted and made again is the same.
- **Benchmarks:** open a pack with 10,000 files; find a path in it; load a file of 1 MB from a pack, with and without the checksum test, next to a plain read of the same file. The targets are checked on a named computer before the release and written in `docs/benchmarks.md`.
- **Prior art:** the test runner, the heap check, the temporary folder and the watch list tests of `rakithq/rakit-template`.

## Out of Scope

- Compression. The format has a field for it, and a later version can add it.
- A patch pack that deletes a file.
- Encryption, signatures and protection against changes on purpose.
- Changes to a pack that exists. The tool makes a new pack.
- Conversion or decoding of images, models and sounds.
- Saved games and other files that a game writes.
- Downloads.
- A store of loaded files, and a ready-made loading queue.
- A function in the C API that makes packs.
- A setting for the position or order of files in a pack.
- Bindings for other languages, consoles and mobile platforms.

## Further Notes

- These decisions go into ADRs in `docs/adr/`: one clear job for the library, an own pack format, the search order with loose files first, many threads for one context, and no compression in the first version.
- These terms go into `GLOSSARY.md` with the first ticket: pack, loose file, source, source list, start path, file list, patch pack, place, host, watch.
- A file that becomes larger moves all files after it in the pack. How much of a pack a game store then sends again is not measured. A patch pack prevents this.
