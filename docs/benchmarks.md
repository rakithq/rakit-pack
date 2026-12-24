# Benchmarks

The C API benchmarks are for development only: the library never links to
them, the build makes them only when `RAKIT_PACK_BUILD_BENCHMARKS` is on,
and the install and the release package do not contain them.

```sh
cmake --preset release -DRAKIT_PACK_BUILD_BENCHMARKS=ON
cmake --build build/release --target rakit_pack_benchmarks
build/release/benchmarks/rakit_pack_benchmarks
```

Each benchmark prints one JSON line with its name (`benchmark`), the number
of samples, the median, the 99th percentile (p99) and the minimum time in
milliseconds, the allocations of the library in all timed samples, and the
commit of the build. `--filter TEXT` runs only the benchmarks whose name has
TEXT.

| Benchmark | What it measures | Target |
| --- | --- | --- |
| `get_version` | 10,000,000 calls of `rkpk_get_version` | none |

The library cannot load files yet, so there are no benchmarks of packs and no
performance targets here. They come with the code that they measure.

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

Shared runners are noisy, so the two jobs are not required checks. Check the
absolute targets on one reference machine, and write the machine and the
numbers in this file.
