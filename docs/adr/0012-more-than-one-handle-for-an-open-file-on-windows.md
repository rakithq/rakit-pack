# 12. More than one handle for an open file on Windows

Status: accepted (2026-12-24)

## Context

The library opens a pack one time, and all threads read from this one open file
([ADR 0010](0010-many-threads-with-one-context.md)). On Linux and macOS, the reads
run at the same time. On Windows, the system does the reads of one ordinary handle
[one after the other](https://learn.microsoft.com/en-us/windows/win32/api/fileapi/nf-fileapi-createfilew),
also when each read has its own position. We measured a thread that reads 64 KB
each 4 ms, as a music stream does, while another thread loads a file of 512 MB
from the same pack. With the pack on the disk, the longest read took more than a
second.

The handle is only one of two causes. The desktop file functions asked for up to
1 GiB with one call, and Windows sends all of such a read to the disk at once. A
small read then waits behind it in the queue of the disk, also when it has a
handle of its own.

Options:

- A. Asynchronous reads: one handle with `FILE_FLAG_OVERLAPPED`, and an event for
  each read.
- B. One ordinary handle, and small parts.
- C. More than one ordinary handle for each open file.
- D. As now, but a large read opens a handle of its own.

## Decision

Option C, with parts of 1 MiB.

We measured the options with one pack of 640 MB, on an Intel Core i5-4670 with 4
cores, a SATA SSD and Windows 11. Other programs used the computer in some of the
rounds, and all rounds count. The options A, B and C have parts of 1 MiB here.

| | Before | A | B | C |
| --- | ---: | ---: | ---: | ---: |
| Small read during a large load, from the disk, 99th percentile | 1,198 ms | 2.8 ms | 88 ms | 2.5 ms |
| The same, longest | 1,224 ms | 26 ms | 1,131 ms | 9.4 ms |
| Small read during a large load, from the file cache, longest | 187 ms | 0.2 ms | 117 ms | 2.3 ms |
| The large load from the disk | 445 MB/s | 410 MB/s | 463 MB/s | 469 MB/s |
| One thread, parts of 64 KB, from the disk | 438 MB/s | 297 MB/s | 415 MB/s | 432 MB/s |
| One thread, one read of 4 KB, from the file cache | 3.1 µs | 6.1 µs | 3.2 µs | 3.2 µs |
| 8 threads, parts of 64 KB, from the file cache | 3,842 MB/s | 5,681 MB/s | 3,878 MB/s | 7,218 MB/s |
| Open and close | 40 µs | 42 µs | 40 µs | 45 µs |

1. The parts must be small in each option. With parts of 1 GiB, the longest read
   from the disk stayed at about one second in the options A, C and D too.
2. Option A makes a game with one thread slower. Each read needs an event and
   takes a slower way through the system, which costs about 3 µs. A stream of
   small parts from the disk also became 30 % slower: the numbers look as if
   Windows does not read ahead for such a handle.
3. With option B, the reads still wait for one lock. It does not go to the thread
   that waited longest, so a small read can miss it many times.
4. Option D is a little simpler, but small reads of many threads still run one
   after the other.
5. An open makes one handle, as before. A read takes the lowest handle that no
   other read has, and makes a new one only when all others are in use. So a game
   with one thread has one handle for each open file, and Windows reads ahead for
   it.
6. An open file has at most 32 handles, because one atomic number of 32 bits
   tells which ones are in use. With more reads at the same time, the others share
   the first handle, and wait.
7. A new handle comes from
   [ReOpenFile](https://learn.microsoft.com/en-us/windows/win32/api/winbase/nf-winbase-reopenfile)
   and not from the path, because another program can put a new file at the path.
   On a network drive, `ReOpenFile` gives the new file too: we saw this in a test.
   So the desktop file functions compare the file IDs of the two handles. They
   ask for the ID of the first handle at the open: later, this question waits
   for the reads of that handle, up to 30 ms in our test.
8. When Windows gives no other handle for the same file, the read shares the first
   one. It is then as slow as before, but it is not an error.
9. Parts of 4 MiB made the longest read three times as long, and did not make the
   load faster. Linux and macOS keep their part size: we have no numbers that
   show the same problem there.

## Consequences

- On Windows, an open file has a small block of memory from the C heap until its
  close, about 300 bytes. An open can fail with `RKPK_ERROR_OUT_OF_MEMORY` because
  of it. An open and its close take about 5 µs longer.
- The program has more open handles when many threads read one file at the same
  time. They stay until the close of the file.
- A large load and a small read share the speed of the disk, so a small read
  still takes longer during a load.
- The numbers are from one computer with a SATA SSD. We did not measure a hard
  disk, an NVMe disk or a real network drive.
