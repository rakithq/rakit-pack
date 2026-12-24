#pragma once

#include <cstdint>
#include <span>

namespace rakit::pack {

// The checksum of the pack format: XXH64 with seed 0. It finds damage, but not
// a change on purpose. Written from the public specification:
// https://github.com/Cyan4973/xxHash/blob/dev/doc/xxhash_spec.md
[[nodiscard]] std::uint64_t xxh64(std::span<const unsigned char> bytes) noexcept;

} // namespace rakit::pack
