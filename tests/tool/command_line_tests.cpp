// Tests of the command line of rakit-pack: which calls it takes, and what the
// commands say about a pack that they cannot read.
#include "rakit_test.hpp"
#include "stored_packs.hpp"
#include "temporary_folder.hpp"
#include "tool.hpp"
#include "tool_support.hpp"

#include <string>
#include <string_view>
#include <vector>

using rakit::pack::tool::run_tool;
using rakit::pack::tool::ToolResult;
using rakit::test::names_in;
using rakit::test::read;
using rakit::test::read_packs_file;
using rakit::test::TemporaryFolder;
using rakit::test::write;

TEST_CASE("a wrong command line gives the exit code 2 and the use of all commands") {
    const std::vector<std::vector<std::string>> command_lines{
        {},
        {""},
        {"make"},
        {"make", "folder"},
        {"make", "folder", "pack", "more"},
        {"pack", "a", "b"},
        {"list"},
        {"list", "pack", "more"},
        {"LIST", "pack"},
        {"extract", "pack"},
        {"extract", "pack", "folder", "more"},
        {"check"},
        {"check", "pack", "more"},
        {"--help"},
    };
    for (const std::vector<std::string>& arguments : command_lines) {
        const ToolResult result = run_tool(arguments);
        CHECK(result.exit_code == 2);
        CHECK(result.output.empty());
        CHECK(result.problems == "usage: rakit-pack make <folder> <pack>\n"
                                 "       rakit-pack list <pack>\n"
                                 "       rakit-pack extract <pack> <folder>\n"
                                 "       rakit-pack check <pack>\n");
    }
}

// A game can use a loose file next to the pack in place of the one in the pack.
// The tool must show the pack itself: a good loose file does not repair it.
TEST_CASE("list, extract and check do not use the loose files next to the pack") {
    const TemporaryFolder data("packs");
    std::string bytes = read_packs_file("version-1.rkpk");
    bytes.at(192) = 'A';
    const std::string pack = data.write(u8"base.rkpk", bytes);
    write(data, "a.txt", read_packs_file("version-1/a.txt"));
    write(data, "B.txt", "a longer loose file, with other bytes than the file in the pack");
    write(data, "only-loose.txt", "text");

    const ToolResult checked = run_tool(std::vector<std::string>{"check", pack});
    CHECK(checked.exit_code == 1);
    CHECK(checked.problems == "rakit-pack: a.txt: the checksum is wrong\n"
                              "rakit-pack: " +
                                  pack + ": the pack is damaged (1 of 9 files)\n");
    const std::string folder = data.path() + "/out";
    CHECK(run_tool(std::vector<std::string>{"extract", pack, folder}).exit_code == 1);
    CHECK(!names_in(folder).contains("a.txt"));
    CHECK(!names_in(folder).contains("only-loose.txt"));
    CHECK(read(folder + "/B.txt") == read_packs_file("version-1/B.txt"));
    const ToolResult listed = run_tool(std::vector<std::string>{"list", pack});
    CHECK(listed.output.starts_with(" 49  B.txt\n"));
    CHECK(!listed.output.contains("only-loose.txt"));
}

TEST_CASE("list, extract and check say why they cannot read a pack") {
    const TemporaryFolder data("packs");
    const std::string good = read_packs_file("version-1.rkpk");
    std::string newer = good;
    newer[4] = 2;
    constexpr std::string_view broken = "not a pack, or a damaged pack";
    struct Case {
        std::string place;
        std::string_view reason;
    };
    const std::vector<Case> cases{
        {.place = data.path() + "/none.rkpk", .reason = "there is no such file"},
        {.place = "", .reason = "cannot read the file"},
        {.place = data.path(), .reason = "a folder, not a pack"},
        {.place = data.write(u8"empty.rkpk", ""), .reason = broken},
        {.place = data.write(u8"menü.txt", "only a text"), .reason = broken},
        {.place = data.write(u8"text.txt", std::string(5000, 'a')), .reason = broken},
        {.place = data.write(u8"cut.rkpk", good.substr(0, 1283)), .reason = broken},
        {.place = data.write(u8"long.rkpk", good + "a"), .reason = broken},
        {
            .place = data.write(u8"newer.rkpk", newer),
            .reason =
                "this rakit-pack does not know the format version or a compression of the pack",
        },
    };
    for (const Case& test : cases) {
        const std::string problem =
            "rakit-pack: " + test.place + ": " + std::string(test.reason) + "\n";
        const std::string folder = data.path() + "/out";
        for (const ToolResult& result : {
                 run_tool(std::vector<std::string>{"list", test.place}),
                 run_tool(std::vector<std::string>{"check", test.place}),
             }) {
            CHECK(result.exit_code == 1);
            CHECK(result.output.empty());
            CHECK(result.problems == problem);
        }
        const ToolResult extracted =
            run_tool(std::vector<std::string>{"extract", test.place, folder});
        CHECK(extracted.exit_code == 1);
        CHECK(extracted.output.empty());
        CHECK(extracted.problems == problem + "rakit-pack: no file was extracted\n");
        // The folder must not be there after that.
        CHECK(!names_in(data.path()).contains("out"));
    }
}
