# 6. One clear job: the bytes of a file, by its path

Status: accepted (2026-12-24)

## Context

A game needs more from its files than their bytes. It decodes images, plays
sounds, keeps loaded files for later use, loads them on other threads, writes
saved games and downloads updates. A file library can grow into each of these
fields. Many engines have such a large asset system, and it knows the types of
the assets, the threads and the graphics card of the engine.

A host that already has some of these parts cannot use such a library, because
its parts and the parts of the library do the same work. Rakit UI and Rakit
Audio already read their files through functions that the host gives, and they
decode the bytes themselves.

Options:

- A. An asset system: types, decoders, a store of loaded files, a loading
  queue and threads.
- B. One job: give the bytes of a file, by its path, from the sources that the
  game added.

## Decision

Option B.

1. Rakit Pack finds a file by its path in the source list, and gives its bytes
   to the game. The sources are packs and folders. All other functions of the
   library serve this job: sources to search, reads of a part of a file, a list
   of the files, and the report of a changed loose file.
2. The library does not look at the contents of a file. It does not decode or
   convert images, models or sounds.
3. A loaded file belongs to the game until the game gives it back. The library
   keeps no store of loaded files.
4. The library makes no threads and has no loading queue. The game calls it from
   its own threads.
5. The library only reads. It writes no saved games and no other files, and it
   downloads nothing. Only the tool makes packs.
6. The core does not call the operating system. It opens and reads files through
   the file functions of the host. The desktop part has ready-made ones.
7. The library does not depend on another Rakit library, and no other Rakit
   library depends on it. A game connects them with a few lines.

A proposal for a new function must serve the job in point 1. If it does not, it
belongs to the game or to another library.

## Consequences

- The C API stays small, and a host can use the library next to its own asset
  system.
- A game writes its own loading thread and its own store of loaded files. The
  guide will show a loading thread.
- The same calls work for a loose file and for a file in a pack, because the
  library promises only bytes.
- A decoder that needs a file format gets the bytes from the game, so a new
  file format needs no change in this library.
