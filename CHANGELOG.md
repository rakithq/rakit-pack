# Changelog

The changes in each release. The rules for the version numbers are in
[docs/adr/0003-semantic-versioning.md](docs/adr/0003-semantic-versioning.md).

## 0.1.0 (2026-12-25)

The first release. Rakit Pack gives a game its files by path, from packs and
folders. The tool `rakit-pack` makes the packs, and the last source that has a
file wins, so a patch is one more pack. During development, a loose file wins
over the file in a pack, and a watch reports each change.
[Getting started](docs/getting-started.md) shows each step. Before 1.0, each minor
version can break the C API and the ABI.

### Features

- **sample:** show a screen and play music from a pack ([#10](https://github.com/rakithq/rakit-pack/pull/10))
- **pack:** report changed loose files ([#9](https://github.com/rakithq/rakit-pack/pull/9))
- **pack:** list the files below a path ([#8](https://github.com/rakithq/rakit-pack/pull/8))
- **pack:** read parts of files from many threads ([#6](https://github.com/rakithq/rakit-pack/pull/6))
- **pack:** list, extract and check packs ([#5](https://github.com/rakithq/rakit-pack/pull/5))
- **pack:** load from more than one source, loose files first ([#4](https://github.com/rakithq/rakit-pack/pull/4))
- **pack:** make a pack and load files from it ([#3](https://github.com/rakithq/rakit-pack/pull/3))
- **pack:** load a file from a folder ([#2](https://github.com/rakithq/rakit-pack/pull/2))
