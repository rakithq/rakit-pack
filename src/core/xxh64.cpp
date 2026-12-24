#include "core/xxh64.hpp"

#include "core/little_endian.hpp"

#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <span>

namespace rakit::pack {
namespace {

// The names, the primes and the rotations are from the specification.
constexpr std::uint64_t prime_1 = 0x9E3779B185EBCA87U;
constexpr std::uint64_t prime_2 = 0xC2B2AE3D27D4EB4FU;
constexpr std::uint64_t prime_3 = 0x165667B19E3779F9U;
constexpr std::uint64_t prime_4 = 0x85EBCA77C2B2AE63U;
constexpr std::uint64_t prime_5 = 0x27D4EB2F165667C5U;

using Lane = std::uint64_t;
constexpr std::size_t lane_count = 4;
constexpr std::size_t stripe_size = lane_count * sizeof(Lane);

std::uint64_t round(std::uint64_t accumulator, Lane lane) noexcept {
    constexpr int rotation = 31;
    return std::rotl(accumulator + (lane * prime_2), rotation) * prime_1;
}

// Step 2 and 3 of the specification: takes all full stripes from the start of
// `bytes`, which has one at least, and joins the four accumulators.
std::uint64_t take_stripes(std::span<const unsigned char>& bytes) noexcept {
    std::array<std::uint64_t, lane_count> accumulators{prime_1 + prime_2, prime_2, 0, 0 - prime_1};
    while (bytes.size() >= stripe_size) {
        const unsigned char* lane = bytes.data();
        for (std::uint64_t& accumulator : accumulators) {
            accumulator = round(accumulator, read_little_endian<Lane>(lane));
            lane += sizeof(Lane);
        }
        bytes = bytes.subspan(stripe_size);
    }
    constexpr std::array<int, lane_count> rotations{1, 7, 12, 18};
    std::uint64_t joined =
        std::rotl(accumulators[0], rotations[0]) + std::rotl(accumulators[1], rotations[1]) +
        std::rotl(accumulators[2], rotations[2]) + std::rotl(accumulators[3], rotations[3]);
    for (const std::uint64_t accumulator : accumulators) {
        joined = ((joined ^ round(0, accumulator)) * prime_1) + prime_4;
    }
    return joined;
}

// Step 5: the bytes after the last full stripe.
std::uint64_t take_rest(std::uint64_t accumulator, std::span<const unsigned char> bytes) noexcept {
    constexpr int lane_rotation = 27;
    constexpr int half_lane_rotation = 23;
    constexpr int byte_rotation = 11;
    while (bytes.size() >= sizeof(Lane)) {
        accumulator ^= round(0, read_little_endian<Lane>(bytes.data()));
        accumulator = (std::rotl(accumulator, lane_rotation) * prime_1) + prime_4;
        bytes = bytes.subspan(sizeof(Lane));
    }
    if (bytes.size() >= sizeof(std::uint32_t)) {
        accumulator ^= read_little_endian<std::uint32_t>(bytes.data()) * prime_1;
        accumulator = (std::rotl(accumulator, half_lane_rotation) * prime_2) + prime_3;
        bytes = bytes.subspan(sizeof(std::uint32_t));
    }
    for (const unsigned char byte : bytes) {
        accumulator ^= byte * prime_5;
        accumulator = std::rotl(accumulator, byte_rotation) * prime_1;
    }
    return accumulator;
}

// Step 6: each bit of the input changes about half of the bits of the result.
std::uint64_t mix(std::uint64_t accumulator) noexcept {
    constexpr unsigned first_shift = 33;
    constexpr unsigned second_shift = 29;
    constexpr unsigned last_shift = 32;
    accumulator ^= accumulator >> first_shift;
    accumulator *= prime_2;
    accumulator ^= accumulator >> second_shift;
    accumulator *= prime_3;
    accumulator ^= accumulator >> last_shift;
    return accumulator;
}

} // namespace

std::uint64_t xxh64(std::span<const unsigned char> bytes) noexcept {
    const std::uint64_t size = bytes.size();
    std::uint64_t accumulator = bytes.size() >= stripe_size ? take_stripes(bytes) : prime_5;
    accumulator += size;
    return mix(take_rest(accumulator, bytes));
}

} // namespace rakit::pack
