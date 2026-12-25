// Tests of the checksum against public test values.
#include "core/xxh64.hpp"
#include "rakit_test.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

using rakit::pack::Xxh64;
using rakit::pack::xxh64;

namespace {

// The first bytes of the test buffer of xxHash: XSUM_fillTestBuffer() in
// https://github.com/Cyan4973/xxHash/blob/v0.8.1/cli/xsum_sanity_check.c
class TestBuffer {
  public:
    TestBuffer() noexcept {
        std::uint64_t generator = 2654435761U;
        for (unsigned char& byte : bytes_) {
            byte = static_cast<unsigned char>(generator >> 56U);
            generator *= 11400714785074694797U;
        }
    }

    [[nodiscard]] std::uint64_t checksum(std::size_t size) const noexcept {
        return xxh64(std::span(bytes_).first(size));
    }

    [[nodiscard]] std::span<const unsigned char> bytes() const noexcept { return bytes_; }

  private:
    std::array<unsigned char, 222> bytes_{};
};

} // namespace

// The values with seed 0 from the table of the same file.
TEST_CASE("xxh64 gives the public test values of xxHash") {
    const TestBuffer buffer;
    CHECK(xxh64({}) == 0xEF46DB3751D8E999U);
    CHECK(buffer.checksum(1) == 0xE934A84ADB052768U);
    CHECK(buffer.checksum(4) == 0x9136A0DCA57457EEU);
    CHECK(buffer.checksum(14) == 0x8282DCC4994E35C8U);
    CHECK(buffer.checksum(222) == 0xB641AE8CB691C174U);
}

// The checksum takes blocks of 32, 8, 4 and 1 bytes. The public table has no
// length next to these limits, so these values are from the program xxhsum
// 0.8.4 of xxHash, for the same test buffer.
TEST_CASE("xxh64 gives the values of xxhsum at the limits of its blocks") {
    const TestBuffer buffer;
    CHECK(buffer.checksum(3) == 0xFF7E1959CB50794AU);
    CHECK(buffer.checksum(5) == 0x9B046FB1397F09A5U);
    CHECK(buffer.checksum(7) == 0x6C83909A9F01ED25U);
    CHECK(buffer.checksum(8) == 0xCDBCF538E71D1348U);
    CHECK(buffer.checksum(9) == 0x554B1AE991EDA6B6U);
    CHECK(buffer.checksum(31) == 0x299B39A290E6D783U);
    CHECK(buffer.checksum(32) == 0x18B216492BB44B70U);
    CHECK(buffer.checksum(33) == 0x55C8DC3E578F5B59U);
    CHECK(buffer.checksum(63) == 0xA9EFBE0FA0F3F4E7U);
    CHECK(buffer.checksum(64) == 0xEF558F8ACAC2B5CDU);
}

TEST_CASE("xxh64 of the parts of a text is the one of the text") {
    const TestBuffer buffer;
    CHECK(Xxh64().value() == 0xEF46DB3751D8E999U);
    for (std::size_t first = 0; first <= buffer.bytes().size(); ++first) {
        Xxh64 two_parts;
        two_parts.add(buffer.bytes().first(first));
        two_parts.add(buffer.bytes().subspan(first));
        CHECK(two_parts.value() == 0xB641AE8CB691C174U);
    }
    for (std::size_t size = 1; size <= 70; ++size) {
        Xxh64 parts;
        std::span<const unsigned char> rest = buffer.bytes();
        while (!rest.empty()) {
            const std::size_t count = std::min(size, rest.size());
            parts.add(rest.first(count));
            rest = rest.subspan(count);
            // A value in the middle changes nothing.
            CHECK(parts.value() == buffer.checksum(buffer.bytes().size() - rest.size()));
        }
    }
}
