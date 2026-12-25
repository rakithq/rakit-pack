#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

namespace rakit::pack {

// The checksum of the pack format: XXH64 with seed 0. It finds damage, but not
// a change on purpose. Written from the public specification:
// https://github.com/Cyan4973/xxHash/blob/dev/doc/xxhash_spec.md
[[nodiscard]] std::uint64_t xxh64(std::span<const unsigned char> bytes) noexcept;

// The same checksum for bytes that come in parts of any size, so that a large
// file does not have to be in memory.
class Xxh64 {
  public:
    Xxh64() noexcept;

    // Adds bytes after all bytes before.
    void add(std::span<const unsigned char> bytes) noexcept;
    // The checksum of all bytes so far.
    [[nodiscard]] std::uint64_t value() const noexcept;

  private:
    static constexpr std::size_t lane_count = 4;
    static constexpr std::size_t stripe_size = lane_count * sizeof(std::uint64_t);

    // Takes all full stripes from the start of `bytes`, and gives the rest.
    std::span<const unsigned char> take_stripes(std::span<const unsigned char> bytes) noexcept;

    std::array<std::uint64_t, lane_count> accumulators_;
    // The bytes after the last full stripe: the first size_ % stripe_size ones.
    std::array<unsigned char, stripe_size> rest_{};
    std::uint64_t size_ = 0;
};

} // namespace rakit::pack
