# Pack format, version 1

A pack is one file that holds many game files. This document is the owner of the
format: the pack writer, the pack reader and the stored packs in `tests/packs/`
follow it. A pack has three parts:

```text
+--------+--------+--------+--------+-----+--------+-----------+
| header | file 1 | zeros  | file 2 | ... | zeros  | file list |
+--------+--------+--------+--------+-----+--------+-----------+
0        64                                        a multiple of 64
```

- All numbers are little-endian and have no sign. All positions and sizes are in
  bytes.
- The position of a file and the position of the file list count from the start
  of the pack.
- Each checksum is XXH64 with seed 0, from the [specification of
  xxHash](https://github.com/Cyan4973/xxHash/blob/dev/doc/xxhash_spec.md).
- The same files with the same paths always give the same pack. A pack has no
  dates, no computer names and no name of its folder.

## Header

The header has 64 bytes.

| Position | Size | Contents |
| --- | --- | --- |
| 0 | 4 | The mark: the letters `RKPK` (52 4B 50 4B) |
| 4 | 4 | Format version: 1 |
| 8 | 8 | Position of the file list |
| 16 | 8 | Size of the file list |
| 24 | 4 | Number of files |
| 28 | 4 | Reserved: 0 |
| 32 | 8 | Checksum of the file list |
| 40 | 16 | Reserved: 0 |
| 56 | 8 | Checksum of the bytes 0 to 55 of the header |

The mark and the format version have the same position in all format versions.
All other fields can be different in another version.

## Files

The bytes of the files come after the header, in the order of their paths. Each
file has the same bytes as in the folder. The writer puts each file at the next
multiple of 64 after the end of the file before it. The first file is at 64. The
bytes between two files, and between the last file and the file list, are 0.

An empty file takes no space. It has the position at which its bytes would
start, so the next file can have the same position.

## File list

The file list is the last part of the pack. It starts at the next multiple of 64
after the last file, and the pack ends where the list ends. The list has one
entry of 48 bytes for each file, and then the bytes of all paths.

| Position in the entry | Size | Contents |
| --- | --- | --- |
| 0 | 8 | Position of the file in the pack |
| 8 | 8 | Size of the file in the pack |
| 16 | 8 | Full size, after decompression |
| 24 | 8 | Checksum of the bytes in the pack |
| 32 | 4 | Position of the path, from the start of the path bytes |
| 36 | 2 | Length of the path |
| 38 | 2 | Compression: 0 = none |
| 40 | 8 | Reserved: 0 |

- With compression 0, the full size is the same as the size in the pack. Version
  1 has no other compression.
- A path is UTF-8, has `/` between its parts, and has no `/` at the start. It
  has 1 to 1,024 bytes. No part is empty, `.` or `..`, and no part has a `\`, a
  `:` or a zero byte.
- The entries are in the byte order of the paths, and each path occurs one time.
  Byte order compares the bytes as numbers with no sign: `B.txt` is before
  `a.txt`, and `a-b.txt` is before `a/b.txt`.
- The path bytes are in the order of the entries. There are no bytes between two
  paths, and none after the last one.

A pack with no files is correct. It has only the header: the position of the
file list is 64, its size is 0, and its checksum is the one of no bytes
(`EF46DB3751D8E999`).

## Example

A pack with the file `a.txt`, which has the three bytes `hi` and a line end. The
pack has 181 bytes. A `*` is for lines with only zeros.

```text
00000000: 52 4b 50 4b 01 00 00 00 80 00 00 00 00 00 00 00  RKPK............
00000010: 35 00 00 00 00 00 00 00 01 00 00 00 00 00 00 00  5...............
00000020: 99 f8 7e 82 df 50 fd cf 00 00 00 00 00 00 00 00  ..~..P..........
00000030: 00 00 00 00 00 00 00 00 c6 a3 66 34 c3 dc be 77  ..........f4...w
00000040: 68 69 0a 00 00 00 00 00 00 00 00 00 00 00 00 00  hi..............
*
00000080: 40 00 00 00 00 00 00 00 03 00 00 00 00 00 00 00  @...............
00000090: 03 00 00 00 00 00 00 00 34 3d 50 92 dd 63 04 d5  ........4=P..c..
000000a0: 00 00 00 00 05 00 00 00 00 00 00 00 00 00 00 00  ................
000000b0: 61 2e 74 78 74                                   a.txt
```

The file list is at 128 (hexadecimal 80) and has 53 bytes (hexadecimal 35): one
entry of 48 bytes, and a path of 5 bytes.

## What the reader checks

When a game adds a pack, the library reads the header and the file list. It
refuses a pack that is not as this document says.

`RKPK_ERROR_UNSUPPORTED_PACK`:

- The mark is right, but the format version is not 1. This check comes directly
  after the mark, because the header of another version can be different.
- An entry has a compression that the library does not know. The full size can
  then be different from the size in the pack.

`RKPK_ERROR_INVALID_PACK`:

- The mark is wrong, or the file is shorter than 8 bytes. A file with the mark
  and version 1 is also refused when it is shorter than the header.
- The checksum of the header or of the file list is wrong.
- A reserved field is not 0.
- The position of the file list is less than 64, or it is not a multiple of 64.
- The pack does not end at the end of the file list. The library compares the
  size of the list with the size of the pack before it asks for memory.
- The file list is too small for the entries of all files.
- The position of a file is not a multiple of 64. A file starts before the end
  of the header or of the file before it, or ends after the start of the file
  list.
- The two sizes of a file with no compression are different.
- A path breaks the rules above, the paths are not in order, or the path bytes
  have a gap or a rest.

The reader accepts a larger gap between two files than the writer makes. It does
not look at the bytes between the files: they change no file. The command `check`
of the tool does.

`rkpk_file_load` compares the checksum of the file that it loads, also for an
empty file. A wrong one gives `RKPK_ERROR_CHECKSUM` and no bytes. A source with
the flag `RKPK_SOURCE_NO_CHECKSUM` does not do this. `rkpk_file_read` gives a part
of a file and compares no checksum, because the checksum is for all bytes of the
file.

The checksums find damage, for example from a bad disk or a download that
stopped. They do not stop a person who changes a pack on purpose.

## What the tool accepts

`rakit-pack make <folder> <pack>` makes a pack that works on all systems. It has
more rules than the format, because a developer on Windows must be able to have
the same files in a folder.

It ignores these files and folders, and shows them:

- names that start with a dot,
- names that end with `.rkpk`, also with uppercase letters,
- links to folders, and junctions on Windows,
- the pack itself, when it is in the folder and has another name. When the file
  there is not a pack, the tool makes no pack, because it would replace a game
  file.

It refuses these names, shows all of them, and then makes no pack:

- a path that breaks the rules of the file list,
- a name with a control character (0 to 31, and 127) or with one of `<`, `>`,
  `"`, `|`, `?` and `*`,
- a name that ends with a dot or a space,
- a device name of Windows: `con`, `prn`, `aux`, `nul`, `com1` to `com9`, `lpt1`
  to `lpt9`, and `com` or `lpt` with `¹`, `²` or `³`. Uppercase letters and an
  extension change nothing: `NUL.txt` is refused too ([Microsoft: naming
  files](https://learn.microsoft.com/en-us/windows/win32/fileio/naming-a-file)),
- two files with paths that differ only in uppercase and lowercase ASCII
  letters, and a file and a folder that differ only so.

It also makes no pack when it cannot read a file or a folder, and when it finds
something that is not a file or a folder, for example a pipe or a link to a file
that is not there. It takes the bytes of the file that a link points to.

The tool writes the new pack to a temporary file next to the old pack, reads it
back, and only then puts it in the place of the old one. The name of the
temporary file is `.rakit-pack-0.tmp`, or a higher number. When the tool is
stopped in the middle, this file can stay. It is safe to delete, and `make`
ignores it.

When a game has the old pack open, Windows can refuse to replace it. The tool
then shows the problem, and the old pack stays. When the name of the pack is a link, the
link stays, and the pack that it points to is replaced.

## How the tool reads a pack

`rakit-pack list`, `extract` and `check` start with all checks of the library.
They read only the pack, and never a loose file next to it. They read it in
parts, so a large file does not need much memory.

`check` then compares the checksum of each file, and looks for bytes between the
files that are not 0. It shows all damaged files, and the first wrong byte of
each gap.

`extract` needs a folder that is empty or not there, and it never replaces a
file. The library reads some paths that `make` refuses, for example `nul.txt`, or
two paths that differ only in uppercase and lowercase letters. Only another
program can make such a pack. `extract` then shows all of these paths and writes
nothing, because Windows would open a device or put two files into one. A file
with a wrong checksum is not written, but the other files are.

## Changes of the format

Before version 1.0 of the library, a new version can need a new format version,
and then new packs. From 1.0, the library reads all format versions of the
releases since 1.0. The reasons for our own format are in
[ADR 0007](adr/0007-own-pack-format.md), and the reasons for no compression are
in [ADR 0008](adr/0008-no-compression-in-the-first-version.md).
