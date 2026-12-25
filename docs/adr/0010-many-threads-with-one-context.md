# 10. Many threads use one context, with no lock in the library

Status: accepted (2026-12-24)

## Context

A game loads files while it draws: a loading thread, or the workers of a job
system, read the next level, and another thread streams music. The library makes
no threads of its own ([ADR 0006](0006-one-clear-job.md)), but it must work when
the game calls it from more than one.

The other Rakit libraries started with the rule "one thread uses a context at a
time". For files, this rule is a problem: a load waits for the disk, and all other
threads then wait for that load.

Most of a context does not change while files are read. The game adds and removes
sources at a few points, for example at the start of a level, and a search only
reads the source list and the file lists of the packs. One pack is one open file
of the operating system, and a read has a position, so many threads can read it at
the same time ([pread](https://man7.org/linux/man-pages/man2/pread.2.html), and
[ReadFile](https://learn.microsoft.com/en-us/windows/win32/api/fileapi/nf-fileapi-readfile)
with an `OVERLAPPED`). Only the table of open files changes: each open takes a
slot in it, and each close gives one back.

Options:

- A. Keep the rule. The game puts its own lock around the library.
- B. One context for each thread.
- C. One lock in the library.
- D. The host gives lock functions, as
  [SQLite](https://www.sqlite.org/c3ref/mutex_methods.html) can take them.
- E. No lock. The source list is read-only while threads use it, and the table of
  open files uses atomic numbers. The functions that change the source list run
  alone.
- F. As E, but the source list can change at any time, too.

## Decision

Option E.

1. Many threads can call `rkpk_file_load`, `rkpk_file_release`, `rkpk_file_open`,
   `rkpk_file_get_size`, `rkpk_file_read`, `rkpk_file_close` and `rkpk_file_list`
   at the same time.
   `rkpk_source_add`, `rkpk_source_remove` and `rkpk_context_destroy` run alone:
   no other thread uses the context during the call.
2. With option A, one large load stops the music, because the lock of the game is
   around the read from the disk. The game cannot make the lock smaller, because
   it does not see what the library does inside a call.
3. With option B, each thread opens each pack and keeps its own copy of the file
   list, and the game must add each source to each context. A file that one thread
   opened cannot go to another one.
4. The core does not call the operating system
   ([C API rules](../c-api-rules.md), section 7), so it has no lock of the system
   for option C. `<mutex>` is not in its set of headers
   ([ADR 0002](0002-no-allocation-standard-library-and-std-expected.md)). A lock
   made of an atomic number and a loop is worse: when the system stops the thread
   that has the lock, all others use the processor and do nothing.
5. With option D, each host must write four more functions, and a mistake there
   shows only sometimes. The table needs so little that a lock does not help.
6. Option F needs a count or a list of the threads that search, so that a source
   does not go while one of them reads it. Each load would pay for that. A game
   knows when it changes its sources, so it can make sure that no load runs.
7. The table has a fixed number of slots, `max_open_files`, and the context makes
   it at its start. A table that grows would move the open files while other
   threads read them, and an open would need memory.
8. Each slot has two atomic values. One says that the slot is taken: the thread
   that sets it can write the open file into the slot. The other one is the
   handle of the file, and the thread stores it last. A thread that finds the
   handle there thus sees all of the open file. A close first takes the handle
   away. Only one thread can do that, so a file closes one time, also when two
   threads close the same handle.
9. A handle has the number of its slot in the low bits, and a count in all other
   bits. The count grows at each open, so an old handle gives
   `RKPK_ERROR_INVALID_HANDLE` also when the slot has a new file. The slot number
   takes only the bits that the table needs. With 64 slots, the count has 57 bits.
   After its last value it starts again, and a handle that the game kept until
   then could name a new file. With a million opens in each second, that takes
   more than 4,000 years. The largest table that the C API allows leaves 32 bits.
10. The library does not count the open files of each source.
    `rkpk_source_remove` runs alone, so it can look at all slots of the table and
    get the same answer. An open and a close then change one number less.
11. The core can use `<atomic>`, for types that are always lock-free only. A
    `static_assert` with `is_always_lock_free` checks each type. On a system
    without them, the standard library can use a hidden lock, and that lock can
    call the operating system. `wait` and `notify` are not allowed, because they
    can block, and `std::atomic_ref` is not, because not all compilers that we
    support have it.

This replaces rule 7.3 of the C API rules for this library, and adds one header to
the set of ADR 0002.

## Consequences

- Reads of many threads wait only for the disk and for the host functions.
- Windows does the reads of one ordinary handle
  [one after the other](https://learn.microsoft.com/en-us/windows/win32/api/fileapi/nf-fileapi-createfilew).
  So the desktop file functions use more than one handle for an open file there
  ([ADR 0012](0012-more-than-one-handle-for-an-open-file-on-windows.md)). File
  functions of the game need such a solution too, or a large load holds up a
  small read from the same pack.
- The allocator, the file functions and the lookup callback of the host must work
  from many threads at the same time. `malloc`, the desktop file functions and the
  desktop watch do. The watch has a lock of its own, outside the library core.
- The game must make sure that the functions of the second group run alone, and
  that no thread closes a file while another one uses it. The library does not
  find such a mistake: a check would need the count of option F.
- While a file is open, its source and the context stay:
  `rkpk_source_remove` and `rkpk_context_destroy` give `RKPK_ERROR_BUSY`. A game
  that forgot to close a file sees this at the end of a level, and not as a crash
  later.
- A game with more open files than `max_open_files` gets
  `RKPK_ERROR_TOO_MANY_OPEN_FILES`. An open looks for a free slot from the start
  of the table, so a very large table with many open files makes an open slower.
- CI runs a test with many threads and
  [ThreadSanitizer](https://clang.llvm.org/docs/ThreadSanitizer.html).
