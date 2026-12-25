#!/usr/bin/env python3
"""Builds the stored pack of format version 1 with none of the C++ code.

    make_version_1.py          compares version-1.rkpk with a new pack
    make_version_1.py --write  writes version-1.rkpk

The script makes the pack of the folder version-1 from the tables of
docs/pack-format.md, with its own XXH64 from the specification of xxHash. The
C++ writer and reader are tested against the stored pack, so one wrong idea
about the format cannot be in both of them and in the pack.

Exit status: 0 when the stored pack is right, 1 when it is not.
"""

import pathlib
import struct
import sys

MASK = 2**64 - 1
PRIMES = (
    0,
    0x9E3779B185EBCA87,
    0xC2B2AE3D27D4EB4F,
    0x165667B19E3779F9,
    0x85EBCA77C2B2AE63,
    0x27D4EB2F165667C5,
)


def rotate(value, count):
    return ((value << count) | (value >> (64 - count))) & MASK


def xxh64_round(accumulator, lane):
    return rotate((accumulator + lane * PRIMES[2]) & MASK, 31) * PRIMES[1] & MASK


def xxh64(data):
    """https://github.com/Cyan4973/xxHash/blob/dev/doc/xxhash_spec.md, seed 0."""
    at = 0
    if len(data) < 32:
        result = PRIMES[5]
    else:
        lanes = [(PRIMES[1] + PRIMES[2]) & MASK, PRIMES[2], 0, -PRIMES[1] & MASK]
        while len(data) - at >= 32:
            for index, lane in enumerate(struct.unpack_from("<4Q", data, at)):
                lanes[index] = xxh64_round(lanes[index], lane)
            at += 32
        result = sum(rotate(lane, count) for lane, count in zip(lanes, (1, 7, 12, 18))) & MASK
        for lane in lanes:
            result = ((result ^ xxh64_round(0, lane)) * PRIMES[1] + PRIMES[4]) & MASK
    result = (result + len(data)) & MASK
    while len(data) - at >= 8:
        result ^= xxh64_round(0, struct.unpack_from("<Q", data, at)[0])
        result = (rotate(result, 27) * PRIMES[1] + PRIMES[4]) & MASK
        at += 8
    if len(data) - at >= 4:
        result ^= struct.unpack_from("<I", data, at)[0] * PRIMES[1] & MASK
        result = (rotate(result, 23) * PRIMES[2] + PRIMES[3]) & MASK
        at += 4
    for byte in data[at:]:
        result ^= byte * PRIMES[5] & MASK
        result = rotate(result, 11) * PRIMES[1] & MASK
    result = (result ^ (result >> 33)) * PRIMES[2] & MASK
    result = (result ^ (result >> 29)) * PRIMES[3] & MASK
    return result ^ (result >> 32)


def pad(pack):
    """Zero bytes up to the next multiple of 64."""
    pack.extend(bytes(-len(pack) % 64))


def make_pack(folder):
    files = {
        path.relative_to(folder).as_posix().encode("utf-8"): path.read_bytes()
        for path in folder.rglob("*")
        if path.is_file()
    }
    pack = bytearray(64)
    entries = bytearray()
    paths = bytearray()
    for path in sorted(files):
        data = files[path]
        pad(pack)
        # Position, size in the pack, full size, checksum, position and length
        # of the path, compression, reserved.
        entries += struct.pack(
            "<QQQQIHHQ", len(pack), len(data), len(data), xxh64(data), len(paths), len(path), 0, 0
        )
        paths += path
        pack += data
    pad(pack)
    file_list = bytes(entries + paths)
    # Mark, format version, position and size of the file list, number of
    # files, reserved, checksum of the file list, reserved.
    header = struct.pack(
        "<4sIQQIIQ16x", b"RKPK", 1, len(pack), len(file_list), len(files), 0, xxh64(file_list)
    )
    pack[:64] = header + struct.pack("<Q", xxh64(header))
    return bytes(pack + file_list)


def main():
    here = pathlib.Path(__file__).resolve().parent
    stored = here / "version-1.rkpk"
    pack = make_pack(here / "version-1")
    if sys.argv[1:] == ["--write"]:
        stored.write_bytes(pack)
        return 0
    if stored.read_bytes() != pack:
        print("version-1.rkpk is not the pack of the folder version-1", file=sys.stderr)
        return 1
    return 0


sys.exit(main())
