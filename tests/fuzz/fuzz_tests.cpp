// The fuzz test of the pack reader: broken packs, made from the stored pack with
// a fixed seed, give an error or a safe list, and no crash. CI runs it in each
// job, with the sanitizers in the sanitizer jobs. The libFuzzer program
// (libfuzzer_main.cpp) runs the same check for longer.
#include "editable_pack.hpp"
#include "made_pack.hpp"
#include "pack_fuzz.hpp"
#include "rakit_test.hpp"
#include "stored_packs.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <string>
#include <string_view>

using rakit::test::check_pack_bytes;
using rakit::test::EditablePack;
using rakit::test::make_pack;
using rakit::test::read_packs_file;
using rakit::test::repair_pack;

namespace {

// A small random number generator (xorshift64), so that each run makes the
// same packs.
class Random {
  public:
    explicit Random(std::uint64_t seed) noexcept : state_(seed) {}
    std::uint64_t next() noexcept {
        state_ ^= state_ << 13U;
        state_ ^= state_ >> 7U;
        state_ ^= state_ << 17U;
        return state_;
    }
    std::size_t below(std::size_t limit) noexcept {
        return static_cast<std::size_t>(next() % limit);
    }

  private:
    std::uint64_t state_;
};

// A number that breaks a position, a size or a count.
std::uint64_t bad_number(Random& random) {
    constexpr auto numbers = std::to_array<std::uint64_t>({
        0,
        1,
        48,
        63,
        64,
        128,
        1284,
        0xFFFF,
        0x7FFFFFFF,
        0xFFFFFFFF,
        0x7FFFFFFFFFFFFFFF,
        0xFFFFFFFFFFFFFFC0,
        0xFFFFFFFFFFFFFFFF,
    });
    return numbers.at(random.below(numbers.size())) + random.below(3) - 1;
}

// One broken copy of `bytes`: a few random changes of one kind.
std::string broken_copy(const std::string& bytes, Random& random) {
    EditablePack pack(bytes);
    const std::size_t list = pack.list();
    constexpr std::string_view path_bytes("/.\\:\0aB\xFF", 8);
    const std::size_t changes = 1 + random.below(4);
    const std::size_t kind = random.below(6);
    for (std::size_t change = 0; change < changes; ++change) {
        const std::size_t position = random.below(pack.bytes.size());
        switch (kind) {
        case 0:
            pack.bytes[position] = static_cast<char>(random.next());
            break;
        case 1:
            // A field of the header.
            pack.set(8 * random.below(8), bad_number(random));
            break;
        case 2:
            // A field of an entry of the file list.
            pack.set(list + (4 * random.below(107)), bad_number(random));
            break;
        case 3:
            pack.bytes[list + random.below(bytes.size() - list)] =
                path_bytes[random.below(path_bytes.size())];
            break;
        case 4:
            // Cut the pack, but leave one byte.
            pack.bytes.resize(1 + position);
            return pack.bytes;
        default:
            pack.bytes.insert(position, pack.bytes, random.below(pack.bytes.size()),
                              random.below(200));
        }
    }
    return pack.bytes;
}

} // namespace

TEST_CASE("fuzz: the stored pack and short files pass") {
    const std::string pack = read_packs_file("version-1.rkpk");
    REQUIRE(pack.size() == 1284);
    CHECK(check_pack_bytes(pack));
    CHECK(check_pack_bytes(""));
    CHECK(check_pack_bytes("RKPK"));
    CHECK(check_pack_bytes(std::string(64, '\0')));
}

// The check gives the pack this name. The load must give the file in the pack,
// and not the pack as a loose file.
TEST_CASE("fuzz: a pack with a file that has the name of the pack passes") {
    CHECK(check_pack_bytes(make_pack({{"test.rkpk", "text"}})));
}

// Without this, the two checksums stop almost each change, and the fuzz test
// never gets to the checks behind them.
TEST_CASE("fuzz: the repair gives a pack that the reader takes again") {
    const std::string good = read_packs_file("version-1.rkpk");
    CHECK(repair_pack(good, true) == good);
    // Another letter in a file, and in the path "B.txt".
    EditablePack changed(good);
    changed.bytes.at(64) = 'x';
    changed.bytes.at(changed.entry(9)) = 'C';
    EditablePack sealed(repair_pack(changed.bytes, false));
    CHECK(sealed.bytes != changed.bytes);
    CHECK(sealed.get<std::uint64_t>(56) != changed.get<std::uint64_t>(56));
    CHECK(sealed.get<std::uint64_t>(sealed.entry(0) + 24) !=
          changed.get<std::uint64_t>(changed.entry(0) + 24));
    // A longer list gets its size.
    EditablePack longer(repair_pack(good + "abc", true));
    CHECK(longer.get<std::uint64_t>(16) == EditablePack(good).get<std::uint64_t>(16) + 3);
}

TEST_CASE("fuzz: broken packs give an error or a safe list, and no crash") {
    const std::string pack = read_packs_file("version-1.rkpk");
    REQUIRE(pack.size() == 1284);
    Random random(0x52414B49545041U);
    constexpr int count = 5000;
    int failures = 0;
    for (int index = 0; index < count; ++index) {
        if (!check_pack_bytes(broken_copy(pack, random))) {
            std::printf("fuzz: pack %d breaks a rule\n", index);
            ++failures;
        }
    }
    CHECK(failures == 0);
}
