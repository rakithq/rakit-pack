# Benchmarks

The C API benchmarks are for development only: the library never links to
them, the build makes them only when `RAKIT_PACK_BUILD_BENCHMARKS` is on,
and the install and the release package do not contain them.

```sh
cmake --preset release -DRAKIT_PACK_BUILD_BENCHMARKS=ON
cmake --build build/release --target rakit_pack_benchmarks
build/release/benchmarks/rakit_pack_benchmarks
```

On Windows, use the "x64 Native Tools Command Prompt for VS", and write `\` in place of
`/` in the path of the program.

Each benchmark prints one JSON line with its name (`benchmark`), the number
of samples, the median, the 99th percentile (p99) and the minimum time in
milliseconds, the allocations of the library in all timed samples, and the
commit of the build. `--filter TEXT` runs only the benchmarks whose name has
TEXT.

| Benchmark | What it measures | Target |
| --- | --- | --- |
| `get_version` | 10,000,000 calls of `rkpk_get_version` | none |
| `open_pack_10000_files` | 10 pairs of `rkpk_source_add` and `rkpk_source_remove` of a pack with 10,000 files | less than 5 ms for each pair |
| `find_10000_paths` | 10,000 pairs of `rkpk_file_open` and `rkpk_file_close` in that pack, each with another path | no allocation |
| `load_1_mb` | 100 loads of a file of 1 MB (1,048,576 bytes) from that pack, with the checksum test | none |
| `load_1_mb_no_checksum` | the same with `RKPK_SOURCE_NO_CHECKSUM` | none |
| `plain_read_1_mb` | 100 times: open a file with the same bytes, read it into new memory, and close it, with the C standard library and no pack | none |

The benchmarks make the pack in the folder for temporary files. The sources have
`RKPK_SOURCE_NO_LOOSE_FILES`, as in a released game: without it, each search also
asks the operating system for a loose file.

## Numbers of the reference machine

The reference machine is an Intel Core Ultra 5 225U laptop with Linux, in its
performance power profile. The numbers are from a GCC 16.2.1 release build
(2026-12-25, before 0.1.0), with the pack on an SSD (btrfs). Each number is the
middle one of the medians of five runs. The medians of the five runs were at most
5% apart.

| Benchmark | Median | For each call | Allocations for each call |
| --- | --- | --- | --- |
| `open_pack_10000_files` | 3.92 ms | 0.39 ms | 3 |
| `find_10000_paths` | 1.97 ms | 0.20 µs | 0 |
| `load_1_mb` | 8.46 ms | 0.085 ms | 1 |
| `load_1_mb_no_checksum` | 2.93 ms | 0.029 ms | 1 |
| `plain_read_1_mb` | 3.11 ms | 0.031 ms | 1 (of the benchmark itself) |

- Both targets are met: the pack opens in less than a tenth of the 5 ms, and a search
  makes no allocation.
- A load without the checksum test takes about as long as the plain read of the same
  bytes.
- The checksum test adds about 0.055 ms for each MB.

The operating system had the files in its memory in all runs. The first read from the
disk takes longer, and these benchmarks do not measure it.

## Compare with the base and the last release in CI

The CI job "C API benchmarks (against the base)" builds the benchmarks of
the pull request and of its base on the same runner, and runs them in turns
with `scripts/compare-benchmarks.py`. A benchmark fails when it is more than
1.10 times slower than the base and also more than 0.01 ms slower. Add
`--no-allocation NAME` to `NO_ALLOCATION` of the job for each benchmark that
must not allocate. The job writes a table to the summary of the run.

The job "C API benchmarks (against the last release)" does the same with the
last version tag that the branch contains. It finds many small slow changes
that together are too much. When the files are the same as in that release,
the job takes the release before it. A failure of this job only does not have
to come from the pull request itself: look at the changes since that release
too. A new benchmark has nothing to compare with until the next release, and
with no release the job only runs the benchmarks. A benchmark that was renamed
or removed after the last release fails the job until the next release.

`plain_read_1_mb` uses no code of the library, so a failure of this benchmark only is
noise of the runner. Shared runners are noisy, so the two jobs are not required
checks. Check the absolute targets on one reference machine, and write the machine and
the numbers in this file.
