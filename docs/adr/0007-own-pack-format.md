# 7. Our own pack format

Status: accepted (2026-12-24)

## Context

A pack is one file that holds many game files. The library must find a file in
it by its path, and give its bytes. The library has no third-party code, and a
search must make no allocation. Players can have a damaged pack, and a broken
pack must give an error and never a crash.

Options:

- A. ZIP, the format of many games and of
  [PhysicsFS](https://icculus.org/physfs/). Many tools open and make it.
- B. The simple formats of old games, for example the PAK format of
  [Quake](https://github.com/id-Software/Quake/blob/master/WinQuake/common.c). A
  reader is very small.
- C. Our own format with only the parts that the library needs.

[The ZIP format](https://pkware.cachefly.net/webdocs/casestudies/APPNOTE.TXT)
has the names and sizes of a file in two places, which can disagree. The names
can have another character set than UTF-8, two files can have the same name, and
the order of the files is free. Each file has a date, so the same folder gives
another ZIP file each time, unless the tool sets the dates. The bytes of a file
start at any position. A reader must refuse or support many parts that a game
does not need, such as encryption and archives in more than one file.

The PAK format of Quake has 56 bytes for each path, 32-bit positions and no
checksums.

## Decision

Option C. The format is in [docs/pack-format.md](../pack-format.md).

1. The file list is sorted by the bytes of the paths. The reader keeps it in
   memory as it is in the pack, so one allocation is enough, and a search halves
   the list at each step with no allocation.
2. Each number has one fixed place and size, and all facts about a file are
   only in the file list. A reader can check the full list before the game loads
   a file.
3. The header, the file list and each file have a checksum. We use XXH64 because
   it has a public specification with test values, and the code is short enough
   to write it ourselves. It finds damage only. A person who changes a pack on
   purpose can also change the checksum, and a stronger checksum does not
   prevent that.
4. Files start at multiples of 64, the size of a cache line on most processors.
   The loaded bytes have the same alignment.
5. The same files give the same bytes on all systems. A build can then compare
   two packs, and the tests can compare with a stored pack.
6. The format has a version and reserved fields, so that it can change.
7. The library only reads packs. The tool `rakit-pack` writes them.

## Consequences

- Other tools cannot open a pack. Developers need `rakit-pack` for all work with
  packs.
- We must keep the format document, the writer and the reader the same. The
  tests use stored packs that a script makes with none of the C++ code.
- From version 1.0, the library must read old format versions.
- The zeros between the files make a pack larger, by up to 63 bytes for each
  file.
- A file that grows can move all files after it. A patch pack, which the game
  adds after the first pack, prevents this.
