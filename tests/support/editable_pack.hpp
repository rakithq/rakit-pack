// A pack in memory that a test changes, to see that the reader refuses it.
#pragma once

#include "core/little_endian.hpp"
#include "core/xxh64.hpp"

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <span>
#include <string>
#include <utility>

namespace rakit::test {

// The positions of the fields are literals here on purpose, from the tables of
// docs/pack-format.md: a wrong constant in the library then fails a test.
class EditablePack {
  public:
    explicit EditablePack(std::string pack) noexcept : bytes(std::move(pack)) {}

    template <class T> [[nodiscard]] T get(std::size_t position) const noexcept {
        return pack::read_little_endian<T>(data() + position);
    }
    template <class T> void set(std::size_t position, T value) noexcept {
        const T stored = pack::little_endian(value);
        std::memcpy(bytes.data() + position, &stored, sizeof(stored));
    }

    // The position of the file list, and of an entry in it.
    [[nodiscard]] std::size_t list() const noexcept {
        return static_cast<std::size_t>(get<std::uint64_t>(8));
    }
    [[nodiscard]] std::size_t entry(std::size_t index) const noexcept {
        return list() + (index * 48);
    }

    // Makes the two checksums right again, so that the reader must find the
    // change itself.
    void seal() noexcept {
        set(32, pack::xxh64(std::span(data(), bytes.size()).subspan(list())));
        seal_header();
    }
    void seal_header() noexcept { set(56, pack::xxh64(std::span(data(), 56))); }

    std::string bytes;

  private:
    [[nodiscard]] const unsigned char* data() const noexcept {
        return reinterpret_cast<const unsigned char*>(bytes.data());
    }
};

} // namespace rakit::test
