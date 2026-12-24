// Tests of `rakit-pack list` with real files: the output and the exit code.
#include "rakit_test.hpp"
#include "stored_packs.hpp"
#include "temporary_folder.hpp"
#include "tool.hpp"
#include "tool_support.hpp"

#include <string>
#include <vector>

using rakit::pack::tool::run_tool;
using rakit::pack::tool::ToolResult;
using rakit::test::pack_of;
using rakit::test::read_packs_file;
using rakit::test::TemporaryFolder;

namespace {

ToolResult list(const std::string& pack) {
    const std::vector<std::string> arguments{"list", pack};
    return run_tool(arguments);
}

} // namespace

TEST_CASE("list shows the size and the path of each file, and the sum") {
    const TemporaryFolder data("list");
    const std::string pack = data.write(u8"menü.rkpk", read_packs_file("version-1.rkpk"));
    const ToolResult result = list(pack);
    CHECK(result.exit_code == 0);
    CHECK(result.output == " 49  B.txt\n"
                           " 28  a-b.txt\n"
                           " 28  a.txt\n"
                           " 20  a/b.txt\n"
                           "  0  empty.bin\n"
                           " 64  exactly-64.bin\n"
                           " 14  menü.txt\n"
                           "200  sound/step.bin\n"
                           " 26  text/lines.txt\n" +
                               pack + ": 9 files, 429 bytes (the pack has 1284 bytes)\n");
    CHECK(result.problems.empty());
}

TEST_CASE("list shows a pack with no files and a pack with one file") {
    const TemporaryFolder data("list");
    const std::string none = data.write(u8"none.rkpk", pack_of({}));
    CHECK(list(none).exit_code == 0);
    CHECK(list(none).output == none + ": 0 files, 0 bytes (the pack has 64 bytes)\n");
    const std::string one = data.write(u8"one.rkpk", pack_of({{.path = "a.txt", .text = ""}}));
    CHECK(list(one).output == "0  a.txt\n" + one + ": 1 file, 0 bytes (the pack has 117 bytes)\n");
}

// The path rules of the library take control characters, but `make` does not.
TEST_CASE("list does not let a path of a pack control the terminal") {
    const TemporaryFolder data("list");
    const std::string pack =
        data.write(u8"base.rkpk", pack_of({{.path = "red\x1B[31m\n9  b", .text = "text"}}));
    CHECK(list(pack).output.starts_with("4  red\\x1B[31m\\x0A9  b\n"));
}
