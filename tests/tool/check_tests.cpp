// Tests of `rakit-pack check` with real files: what it finds, the output and the
// exit code.
#include "editable_pack.hpp"
#include "rakit_test.hpp"
#include "stored_packs.hpp"
#include "temporary_folder.hpp"
#include "tool.hpp"
#include "tool_support.hpp"

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

using rakit::pack::tool::run_tool;
using rakit::pack::tool::ToolResult;
using rakit::test::EditablePack;
using rakit::test::pack_of;
using rakit::test::read_packs_file;
using rakit::test::TemporaryFolder;

namespace {

ToolResult check(const std::string& pack) {
    const std::vector<std::string> arguments{"check", pack};
    return run_tool(arguments);
}

} // namespace

TEST_CASE("check finds nothing in a good pack") {
    const TemporaryFolder data("check");
    const std::string pack = data.write(u8"menü.rkpk", read_packs_file("version-1.rkpk"));
    const ToolResult result = check(pack);
    CHECK(result.exit_code == 0);
    CHECK(result.output == pack + ": 9 files, no damage\n");
    CHECK(result.problems.empty());

    const std::string none = data.write(u8"none.rkpk", pack_of({}));
    CHECK(check(none).exit_code == 0);
    CHECK(check(none).output == none + ": 0 files, no damage\n");
}

TEST_CASE("check names each damaged file, and not only the first") {
    const TemporaryFolder data("check");
    EditablePack bytes(read_packs_file("version-1.rkpk"));
    // The first byte of a.txt, and the last one of sound/step.bin.
    bytes.bytes.at(192) = 'A';
    bytes.bytes.at(647) = static_cast<char>(bytes.bytes.at(647) + 1);
    // An empty file has a checksum too.
    bytes.set<std::uint64_t>(bytes.entry(4) + 24, 1);
    bytes.seal();
    const std::string pack = data.write(u8"base.rkpk", bytes.bytes);
    const ToolResult result = check(pack);
    CHECK(result.exit_code == 1);
    CHECK(result.output.empty());
    CHECK(result.problems == "rakit-pack: a.txt: the checksum is wrong\n"
                             "rakit-pack: empty.bin: the checksum is wrong\n"
                             "rakit-pack: sound/step.bin: the checksum is wrong\n"
                             "rakit-pack: " +
                                 pack + ": the pack is damaged (3 of 9 files)\n");
}

TEST_CASE("check finds bytes between the files that are not 0") {
    const TemporaryFolder data("check");
    std::string bytes = read_packs_file("version-1.rkpk");
    // After B.txt, and between the last file and the file list. The files are
    // good, so a game sees no difference.
    bytes.at(113) = 1;
    bytes.at(120) = 1;
    bytes.at(767) = 1;
    const std::string pack = data.write(u8"base.rkpk", bytes);
    const ToolResult result = check(pack);
    CHECK(result.exit_code == 1);
    CHECK(result.problems ==
          "rakit-pack: " + pack + ": the byte at 113 is in no file, but it is not 0\n" +
              "rakit-pack: " + pack + ": the byte at 767 is in no file, but it is not 0\n" +
              "rakit-pack: " + pack + ": the pack is damaged (0 of 9 files)\n");
}

// The reader takes a gap of any size.
TEST_CASE("check reads all of a large gap and all of a large file") {
    const TemporaryFolder data("check");
    constexpr std::size_t large = 3'000'000;
    const std::string text(large, 'a');
    EditablePack bytes(pack_of({{.path = "a.txt", .text = "a"}, {.path = "b.txt", .text = text}}));
    const std::string good = data.write(u8"good.rkpk", bytes.bytes);
    CHECK(check(good).exit_code == 0);
    bytes.bytes.at(128 + large - 1) = 'b';
    const std::string damaged = data.write(u8"damaged.rkpk", bytes.bytes);
    CHECK(check(damaged).problems.starts_with("rakit-pack: b.txt: the checksum is wrong\n"));

    // The bytes of b.txt become a gap: the file is now empty and at its end.
    constexpr std::uint64_t end = 128 + large;
    static_assert(end % 64 == 0);
    bytes.set(bytes.entry(1), end);
    bytes.set<std::uint64_t>(bytes.entry(1) + 8, 0);
    bytes.set<std::uint64_t>(bytes.entry(1) + 16, 0);
    bytes.set<std::uint64_t>(bytes.entry(1) + 24, 0xEF46DB3751D8E999U);
    bytes.bytes.replace(128, large, std::string(large, '\0'));
    bytes.seal();
    CHECK(check(data.write(u8"zeros.rkpk", bytes.bytes)).exit_code == 0);
    bytes.bytes.at(end - 2) = 'x';
    const std::string gap = data.write(u8"gap.rkpk", bytes.bytes);
    CHECK(check(gap).problems.contains(": the byte at " + std::to_string(end - 2) +
                                       " is in no file, but it is not 0\n"));
}

TEST_CASE("check finds each changed byte of a pack") {
    const TemporaryFolder data("check");
    const std::string good = read_packs_file("version-1.rkpk");
    for (std::size_t position = 0; position < good.size(); ++position) {
        std::string bytes = good;
        bytes[position] = static_cast<char>(bytes[position] + 1);
        const ToolResult result = check(data.write(u8"base.rkpk", bytes));
        CHECK(result.exit_code == 1);
        CHECK(result.output.empty());
    }
}

TEST_CASE("check does not let a path of a pack control the terminal") {
    const TemporaryFolder data("check");
    std::string bytes = pack_of({{.path = "red\x1B[31m", .text = "text"}});
    bytes.at(64) = 'T';
    CHECK(check(data.write(u8"base.rkpk", bytes))
              .problems.starts_with("rakit-pack: red\\x1B[31m: the checksum is wrong\n"));
}
