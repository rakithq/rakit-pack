# 8. No compression in the first version

Status: accepted (2026-12-24)

## Context

Many archive formats compress their files. A smaller pack uses less of the disk,
and with a slow disk it can also load faster. But a decompressor is code that
reads bytes from outside, so it must be safe with all bytes, and it needs time
and memory at each load.

Large game files are often compressed already: PNG images, and Ogg Vorbis music.
A second compression makes them only a little smaller. Text, levels and WAV
sounds do become smaller.

Options:

- A. Use a library such as [zstd](https://github.com/facebook/zstd) or
  [LZ4](https://github.com/lz4/lz4). It would be the first third-party code in
  the library.
- B. Write our own decompressor. It would be much code that must be safe with
  damaged bytes.
- C. No compression now, but a field for it in the format.

## Decision

Option C.

1. Each file has the same bytes in the pack as in the folder. A load is one read
   into the memory of the game, with no second buffer.
2. A game will be able to read a part of a file, for example music in small
   parts. With no compression, this is one read at a position. A compressed file
   would need blocks, a table of them and memory for one block.
3. Each entry of the file list has a number for the compression and two sizes. A
   later version can add a compression with these fields. A library that does
   not know it gives `RKPK_ERROR_UNSUPPORTED_PACK`.
4. We did not measure how much a compression helps a real game. A later decision
   needs such numbers: the size of the pack and the time of a load.

## Consequences

- A pack has about the size of its folder.
- The library has no third-party code and no decompressor that a broken pack can
  attack.
- A game that wants small files compresses them itself before it makes the pack,
  and decompresses the loaded bytes.
- An installer or a store can still compress the pack for a download.
