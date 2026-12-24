# 9. The last source wins, and a loose file wins over its pack

Status: accepted (2026-12-24)

## Context

A game can have more than one pack and folder: the game itself, a patch, and
files of the player. Two of them can have a file with the same path, so the
library needs one clear rule for which file the game gets.

During development, a developer changes one file and wants to see it at once. A
new pack for each change takes time. The code of the game must not know if a
file comes from a pack or from a folder.

Options for more than one source:

- A. The last source that the game added wins.
- B. The game gives each source a number for its priority.

Options for loose files:

- C. No rule for them. A developer adds a folder as one more source at the end.
- D. A pack wins over the loose files in its folder. In
  [Quake](https://github.com/id-Software/Quake/blob/master/WinQuake/common.c),
  a game folder goes into the search path before its packs, so a file in a pack
  hides the loose file.
- E. All loose files win over all packs.
- F. Each pack has its own loose files: the ones in its folder. The search tries
  them directly before the pack.

## Decision

Options A and F.

1. The search starts at the last source, and the first file that it finds wins.
   A patch is a normal pack at the end of the list. With numbers for the
   priority (option B), two sources can have the same number, and that needs one
   more rule.
2. For a pack, the search first tries the loose file in the folder that contains
   the pack. A developer puts one file there, and the code of the game does not
   change. With option C, the game needs one more source for each pack during
   development, with the correct start path and at the correct position, and
   other code for the release.
3. With option D, a changed file has no effect while a pack has the same path.
4. The loose files of a pack have the position of the pack in the list. With
   option E, a loose file next to the first pack would also win over a patch in
   another folder, and the order of the list would not tell which file wins.
5. Two packs in one folder with the same start path have the same loose files.
   The search tries them one time, for the later pack, because a second try
   gives the same answer and costs an open of a file. The library compares the
   text of the two folders byte for byte: it does not ask the operating system
   if two texts name the same folder. `game` and `./game` thus cost one more
   try, but the result is the same.
6. Only "not found" lets the search go on. When a loose file is there but cannot
   be read, the load gives that error. An older file from the pack in its place
   would hide the problem from the developer.
7. A flag, `RKPK_SOURCE_NO_LOOSE_FILES`, turns the loose files of a pack off.
   The rule is on by default, because a developer who does not know the flag
   then sees the changed file.

## Consequences

- During development, a loose file and a file in a pack need the same code.
- A released game sets the flag for its packs. Without it, each file next to a
  pack can replace a file of the game. The flag does not protect a game: a
  person who can write into the folder can also change the pack.
- An old loose file that a developer forgot hides the file in the pack, also the
  one in a new patch in the same folder.
- Without the flag, a load of a file in a pack first tries to open a file that is
  usually not there. The search does this one time for each folder.
- File functions of a host must give "not found" also for a name that the
  system cannot have. Another error would hide the file in the pack.
- A program that must read only the pack, for example to check it, sets the flag.
