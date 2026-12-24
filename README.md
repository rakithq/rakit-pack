<picture>
  <source media="(prefers-color-scheme: dark)" srcset="docs/images/logo/rakit-pack-wordmark-dark.svg">
  <img alt="Rakit Pack" src="docs/images/logo/rakit-pack-wordmark-light.svg" height="72">
</picture>

# Rakit Pack

Game files from packs and folders, by path.

Rakit Pack is a C++23 library with a stable C API. The game adds packs and
folders as sources, and asks for a file by its path. A pack is one file that
holds many game files. A free command-line tool will make the packs.

> **Status: in development.** There is no release yet, and the library cannot
> load files yet. Today it has only the version and build option functions,
> the build files and the tests. Before 1.0, each minor version can break the
> API.

## Build

Needs CMake 3.28 or later, Ninja, and a C++23 compiler with `std::expected`
(MSVC 2022 17.3, GCC 13, Clang 19, Apple Clang 15, or later).

```sh
cmake --workflow --preset ci-sanitize     # Linux and macOS
cmake --workflow --preset ci-sanitize-msvc  # Windows, from a developer prompt
```

Other presets: `debug`, `release`, `sanitize`, `abi`. Use
`cmake --list-presets` to see all.

To run some test cases only, give a part of the name:

```sh
build/debug/tests/rakit_pack_capi_tests version
```

### Build options

Rakit Pack has no build options yet. Build options change the compiled
library, but never the public header or the ABI
([docs/c-api-rules.md](docs/c-api-rules.md), section 10).
`rkpk_get_build_options()` gives the options of a compiled library. A build
with another build system can set them in a user config file:
[config/rakit_pack_config_example.h](config/rakit_pack_config_example.h)
tells how, and
[tests/foreign_build/CMakeLists.txt](tests/foreign_build/CMakeLists.txt)
shows such a build.

## Code style

Read [docs/coding-conventions.md](docs/coding-conventions.md). To check the
format and run clang-tidy with the same tool versions as CI:

```sh
python3 -m venv .venv
.venv/bin/pip install -r scripts/tools-requirements.txt
export PATH="$PWD/.venv/bin:$PATH"
scripts/check-format.sh
CC=clang CXX=clang++ cmake --preset ci-sanitize -B build/clang
cmake --build build/clang
scripts/run-clang-tidy.sh build/clang
```

## Benchmarks

The C API benchmarks and the CI compare with the base commit and the last
release are in [docs/benchmarks.md](docs/benchmarks.md).

## ABI check

```sh
sh scripts/abi-check.sh develop
sh scripts/abi-check.sh --options
```

It needs Linux, Python 3, and `abidiff` and `abidw` (package
`abigail-tools`). The second command checks that the build options do not
change the ABI. See [docs/c-api-rules.md](docs/c-api-rules.md), sections 9
and 10.

## Releases

There is no release yet. Each release will have a tag `vX.Y.Z` on `main`. The
steps to make a release are in [docs/releasing.md](docs/releasing.md).

## License

zlib. See [LICENSE](LICENSE).
