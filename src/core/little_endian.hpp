#pragma once

#include <bit>
#include <cstring>
#include <type_traits>

namespace rakit::pack {

// Changes a number between the byte order of this computer and little-endian,
// the byte order of a pack. The same change works in both directions.
template <class T> [[nodiscard]] constexpr T little_endian(T value) noexcept {
    static_assert(std::is_unsigned_v<T>);
    if constexpr (std::endian::native == std::endian::big) {
        return std::byteswap(value);
    }
    return value;
}

// Reads a little-endian number from the sizeof(T) bytes at `bytes`, which can
// have any alignment.
template <class T> [[nodiscard]] T read_little_endian(const unsigned char* bytes) noexcept {
    T value{};
    std::memcpy(&value, bytes, sizeof(value));
    return little_endian(value);
}

} // namespace rakit::pack
