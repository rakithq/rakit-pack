// Tests of the rules for the paths of a new pack: the paths of a folder go in,
// and the problems come out. Most of these names cannot be on a Windows disk,
// so no folder is necessary.
#include "path_problems.hpp"
#include "rakit_test.hpp"

#include <algorithm>
#include <string>
#include <utility>
#include <vector>

using rakit::pack::tool::find_path_problems;
using rakit::pack::tool::Problem;

namespace {

std::vector<Problem> problems_of(std::vector<std::string> paths) {
    std::ranges::sort(paths);
    return find_path_problems(paths);
}

// The problems with one line for each: "PATH: REASON".
std::string text_of(std::vector<std::string> paths) {
    std::string text;
    for (const Problem& problem : problems_of(std::move(paths))) {
        text += problem.path + ": " + problem.reason + "\n";
    }
    return text;
}

// The reason why `path` is refused, or an empty text when there is not exactly
// one problem with this path.
std::string reason_for(const std::string& path) {
    const std::vector<Problem> problems = problems_of({path});
    return problems.size() == 1 && problems.front().path == path ? problems.front().reason : "";
}

} // namespace

TEST_CASE("path problems accept names that work on all systems") {
    CHECK(problems_of({}).empty());
    CHECK(problems_of({"a.txt", "a/b.txt", "menü/日本.txt", "with space/~!@#$%&()[]{};,'+=-_",
                       "..a", "a..b", "conx", "com10", "com", "auxiliary.txt", "x.con", "lpt",
                       "lptx", "common.txt", "company/logo.png", std::string(1024, 'a')})
              .empty());
}

TEST_CASE("path problems find characters that Windows cannot use") {
    for (const char* name : {"a<b", "a>b", "a\"b", "a|b", "a?b", "a*b", "a:b", "a\\b"}) {
        const std::string character(1, name[1]);
        CHECK(reason_for(name) == "the name has the character " + character);
    }
}

TEST_CASE("path problems find control characters") {
    for (const char* name : {"a\nb", "a\x01", "\x1F", "a\x7F"}) {
        CHECK(reason_for(name) == "the name has a control character");
    }
    CHECK(reason_for(std::string("a\0b", 3)) == "the name has a control character");
}

TEST_CASE("path problems find a dot or a space at the end of a name") {
    CHECK(reason_for("a.") == "the name ends with a dot");
    CHECK(reason_for("a.txt ") == "the name ends with a space");
}

TEST_CASE("path problems find the device names of Windows") {
    const std::string reason = "the name is a device name of Windows";
    for (const char* name : {
             "con",
             "prn",
             "aux",
             "nul",
             "com1",
             "com9",
             "lpt1",
             "lpt9",
             "CON",
             "Aux",
             "cOm3",
             "nul.txt",
             "NUL.tar.gz",
             "con .txt",
             "com¹",
             "COM².log",
             "lpt³",
         }) {
        CHECK(reason_for(name) == reason);
    }
    for (const char* name : {"com0", "lpt0", "com¹x", "co", "con-1"}) {
        CHECK(problems_of({name}).empty());
    }
}

TEST_CASE("path problems find text that is not UTF-8") {
    CHECK(reason_for("a\xFF.txt") == "the name is not valid UTF-8");
    CHECK(reason_for("\xED\xA0\x80") == "the name is not valid UTF-8");
}

TEST_CASE("path problems find a path that is too long") {
    CHECK(reason_for(std::string(1025, 'a')) == "the path is longer than 1024 bytes");
}

TEST_CASE("path problems give each reason of a name") {
    CHECK(text_of({"aux.?. "}) == "aux.?. : the name has the character ?\n"
                                  "aux.?. : the name ends with a space\n"
                                  "aux.?. : the name is a device name of Windows\n");
}

TEST_CASE("path problems name a bad folder one time, and all files below it with problems") {
    CHECK(text_of({"aux/a.txt", "aux/b.txt", "aux/c?.txt", "good/a.txt", "good/nul"}) ==
          "aux: the name is a device name of Windows\n"
          "aux/c?.txt: the name has the character ?\n"
          "good/nul: the name is a device name of Windows\n");
}

TEST_CASE("path problems find paths that differ only in ASCII letters") {
    CHECK(text_of({"B.txt", "b.TXT", "b.txt", "c.txt"}) ==
          "b.TXT: differs from B.txt only in uppercase and lowercase letters\n"
          "b.txt: differs from B.txt only in uppercase and lowercase letters\n");
    CHECK(problems_of({"Data/a.txt", "data/A.txt"}).size() == 1);
    // Only the full paths count, and only ASCII letters.
    CHECK(problems_of({"Data/a.txt", "data/b.txt"}).empty());
    CHECK(problems_of({"Ü.txt", "ü.txt"}).empty());
    CHECK(problems_of({"@", "`", "[", "{"}).empty());
}

// Windows cannot have a file and a folder with the same name.
TEST_CASE("path problems find a file and a folder that differ only in ASCII letters") {
    CHECK(text_of({"Data", "data-1", "data/a.txt", "data/b.txt"}) ==
          "data: differs from Data only in uppercase and lowercase letters\n");
    CHECK(text_of({"X/a.txt", "x"}) ==
          "X: differs from x only in uppercase and lowercase letters\n");
}

// A folder on a disk cannot have this, but a pack can.
TEST_CASE("path problems find a file that is also a folder") {
    CHECK(text_of({"a/b", "a/b/c.txt", "a/b/d.txt"}) ==
          "a/b: the name of a file and of a folder\n");
}
