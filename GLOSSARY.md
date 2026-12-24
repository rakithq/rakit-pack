# Rakit Pack

Rakit Pack gives a game the bytes of its files by their paths. The files come from packs and folders, and the game code does not know from which one.

## Language

### Files and packs

**Pack**:
One file that holds many game files, with a file list. Its name usually ends with `.rkpk`. The tool makes it from a folder.
_Avoid_: Archive, bundle, PAK, container

**Loose file**:
A normal file in a folder on the disk, which is not in a pack. Developers change loose files during development. A loose file in the folder of a pack wins over the pack.
_Avoid_: Raw file, override

**File list**:
The part of a pack that says which files are in it: their paths, positions, sizes and checksums, in the order of the paths. The function `rkpk_file_list` is something else: it lists the files below a path, from all sources.
_Avoid_: Directory, index, table of contents

**Patch pack**:
A pack that the game adds after the other packs, so that its files replace files of the same path. It is a normal pack.
_Avoid_: Update pack, delta, mod

### Sources

**Source**:
A pack or a folder that the game added to a context. The library searches it for files.
_Avoid_: Mount, archive, provider

**Source list**:
The sources of a context, in the order in which the game added them. The last source that has a file wins.
_Avoid_: Search path, mount table

**Path**:
The name of a file in the sources, for example `sound/step.wav`. It is the same on all systems and follows the path rules.
_Avoid_: Filename, URL, key

**Start path**:
A path that all files of a source get in front of their own path, for example `player/`. Files of the source are only below it.
_Avoid_: Mount point, prefix, root

**Place**:
Where a pack, a folder or a loose file is, as the host file functions understand it, for example `game/base.rkpk`. The path rules do not apply to it.
_Avoid_: Location, real path, native path

### Open files

**Open file**:
A file that the game opened to read parts of it, for example music. It stays on the source that the search found until the game closes it.
_Avoid_: Stream, file object, descriptor

### Around the library

**Host**:
The game or the engine that uses the library. It gives the allocator and the file functions.
_Avoid_: Client, user, application

**Lookup**:
One try of the library to find a file at a place: a loose file or a file in a folder source. The host can get a call before each lookup.
_Avoid_: Probe, query

**Watch**:
The optional desktop part that reports the paths of loose files that changed, so that the game can load them again. It gets the places from the lookups of a context.
_Avoid_: File monitor, hot reload
