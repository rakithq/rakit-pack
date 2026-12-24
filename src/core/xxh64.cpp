#include "core/xxh64.hpp"

#include "core/little_endian.hpp"

#include <algorithm>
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

std::uint64_t round(std::uint64_t accumulator, Lane lane) noexcept {
    constexpr int rotation = 31;
    return std::rotl(accumulator + (lane * prime_2), rotation) * prime_1;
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

// Step 1 of the specification.
Xxh64::Xxh64() noexcept : accumulators_{prime_1 + prime_2, prime_2, 0, 0 - prime_1} {}

// Step 2.
std::span<const unsigned char> Xxh64::take_stripes(std::span<const unsigned char> bytes) noexcept {
    // A copy: the compiler cannot know that `bytes` are not the members, and
    // would write them to memory after each round.
    std::array<std::uint64_t, lane_count> accumulators = accumulators_;
    while (bytes.size() >= stripe_size) {
        const unsigned char* lane = bytes.data();
        for (std::uint64_t& accumulator : accumulators) {
            accumulator = round(accumulator, read_little_endian<Lane>(lane));
            lane += sizeof(Lane);
        }
        bytes = bytes.subspan(stripe_size);
    }
    accumulators_ = accumulators;
    return bytes;
}

void Xxh64::add(std::span<const unsigned char> bytes) noexcept {
    const auto rest_size = static_cast<std::size_t>(size_ % stripe_size);
    size_ += bytes.size();
    if (rest_size > 0) {
        // Fill the stripe that the part before this one started.
        const std::size_t count = std::min(stripe_size - rest_size, bytes.size());
        std::ranges::copy(bytes.first(count), rest_.data() + rest_size);
        bytes = bytes.subspan(count);
        if (rest_size + count < stripe_size) {
            return;
        }
        take_stripes(rest_);
    }
    std::ranges::copy(take_stripes(bytes), rest_.data());
}

// Steps 3 to 6.
std::uint64_t Xxh64::value() const noexcept {
    std::uint64_t accumulator = prime_5;
    if (size_ >= stripe_size) {
        constexpr std::array<int, lane_count> rotations{1, 7, 12, 18};
        accumulator =
            std::rotl(accumulators_[0], rotations[0]) + std::rotl(accumulators_[1], rotations[1]) +
            std::rotl(accumulators_[2], rotations[2]) + std::rotl(accumulators_[3], rotations[3]);
        for (const std::uint64_t lane : accumulators_) {
            accumulator = ((accumulator ^ round(0, lane)) * prime_1) + prime_4;
        }
    }
    accumulator += size_;
    const auto rest_size = static_cast<std::size_t>(size_ % stripe_size);
    return mix(take_rest(accumulator, std::span(rest_).first(rest_size)));
}

std::uint64_t xxh64(std::span<const unsigned char> bytes) noexcept {
    Xxh64 checksum;
    checksum.add(bytes);
    return checksum.value();
}

} // namespace rakit::pack
