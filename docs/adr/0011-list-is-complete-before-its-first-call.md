# 11. A list is complete before its first call, and the host reads the subfolders

Status: accepted (2026-12-24)

## Context

A game lists the files below a path, for example to find its missions or the
scripts of a player. The files come from all sources. The game gets each path one
time, in the byte order of the full paths, and its callback can load files during
the list.

The file list of a pack is in this order already. A folder is not: the operating
system gives the names of a folder in any order. A list folder by folder does not
give the order of the full paths either. `a-b.txt` comes before `a.txt`, and
`a.txt` before `a/b.txt`, because the bytes of `-`, `.` and `/` are 0x2D, 0x2E and
0x2F. So the files of the folder `a` come after some names next to it and before
other ones.

Options for the time of the calls:

- A. Collect all paths, sort them, and then call the callback of the game.
- B. Merge the sources during the calls. The library reads and sorts one folder at
  a time, and keeps a place in each source.
- C. Call the callback for each file as the host gives it. The game sorts the paths
  and removes the ones that are there more than one time.

Options for the subfolders of a folder source:

- D. The host function gives all files below a folder, also the ones in its
  subfolders.
- E. The host function gives the entries of one folder, and says which of them are
  folders. The library goes into them.

## Decision

Options A and D.

1. The library copies the paths of all sources into memory of the host allocator,
   sorts them and removes the repeated ones. Then it calls the callback of the
   game. The memory has its own tag, `RKPK_MEMORY_TAG_LIST`, and goes back before
   the call returns.
2. An error, for example a folder with no read permission, thus comes with no call.
   With options B and C, the game can already have half of the files at the error,
   and must undo what it did with them.
3. The callback can load files, start another list, and make or delete files. The
   running list does not change, because the library does not read a folder any
   more. With option B, a file that the callback makes is sometimes in the list and
   sometimes not.
4. Option B needs less memory only when the sources have many folders: it must also
   keep all names of a folder to sort them. A list is a rare call, at the start of
   a game or of a menu. 10,000 files with paths of 40 bytes need a little more than
   1 MB for the time of the call.
5. Option C moves the work to each game. A game that forgets to sort works on one
   computer and gives another result on the next one.
6. Only the host knows which folder is a link. A link can lead back to a folder
   above it, and a walk that follows it does not end. With option E, each host must
   report the links correctly, and the library must join the places and call the
   host for each folder. With option D, one function of the host knows all of this,
   and a host with its files in another form, for example in memory, does not need
   folders at all.
7. The host gives the paths in any order and with no check. The library leaves out
   the paths that break the path rules or are too long, so all hosts give the same
   list, and a load takes each path of it.
8. The callback of the library can stop the host, because the library can have no
   memory for a path. The library keeps the reason, so the host only returns.

## Consequences

- The game gets no path before the library has read the folder in all sources. A
  list of `/` with a loose file folder reads all of the folder that has the game,
  so a game lists a subfolder.
- A list needs memory and can fail with `RKPK_ERROR_OUT_OF_MEMORY`. A load finds a
  file with no allocation, as before.
- `rkpk_file_functions` has one more necessary function. A host that never lists
  files must write it too, but it can give `RKPK_ERROR_NOT_FOUND` for each folder.
- A subfolder that cannot be read stops the list, also when the game does not need
  its files. The game sees the problem, as in a search
  ([ADR 0009](0009-search-order-with-loose-files-first.md)).
- The host function must have its own protection against deep folders. The desktop
  one keeps its list of folders on the C heap and not on the stack.
