// Tests of `rakit-pack extract` with real folders: the files, the output and the
// exit code.
#include "rakit_test.hpp"
#include "stored_packs.hpp"
#include "temporary_folder.hpp"
#include "tool.hpp"
#include "tool_support.hpp"

#include <filesystem>
#include <string>
#include <system_error>
#include <vector>

#ifndef _WIN32
#include <sys/resource.h>
#include <sys/stat.h>
#include <unistd.h>

#include <csignal>
#endif

using rakit::pack::tool::run_tool;
using rakit::pack::tool::ToolResult;
using rakit::test::names_in;
using rakit::test::native;
using rakit::test::pack_of;
using rakit::test::read;
using rakit::test::read_packs_file;
using rakit::test::TemporaryFolder;
using rakit::test::version_1_files;
using rakit::test::write;

namespace {

ToolResult extract(const std::string& pack, const std::string& folder) {
    const std::vector<std::string> arguments{"extract", pack, folder};
    return run_tool(arguments);
}

ToolResult make(const std::string& folder, const std::string& pack) {
    const std::vector<std::string> arguments{"make", folder, pack};
    return run_tool(arguments);
}

bool exists(const std::string& path) {
    std::error_code error;
    return std::filesystem::exists(std::filesystem::symlink_status(native(path), error));
}

} // namespace

TEST_CASE("extract and then make gives the same pack") {
    const TemporaryFolder data("extract");
    const std::string pack = data.write(u8"日本.rkpk", read_packs_file("version-1.rkpk"));
    // The folder is new, and so is the one above it.
    const std::string folder = data.path() + "/new/menü";
    const ToolResult result = extract(pack, folder);
    CHECK(result.exit_code == 0);
    CHECK(result.output == folder + ": 9 files, 429 bytes\n");
    CHECK(result.problems.empty());
    CHECK(names_in(folder) == "B.txt a a-b.txt a.txt empty.bin exactly-64.bin menü.txt sound text");
    for (const auto& file : version_1_files) {
        const std::string path = "/" + std::string(file.path);
        CHECK(exists(folder + path));
        CHECK(read(folder + path) == read_packs_file("version-1" + path));
    }
    const std::string again = data.path() + "/again.rkpk";
    CHECK(make(folder, again).exit_code == 0);
    CHECK(read(again) == read(pack));
}

TEST_CASE("extract takes an empty folder and a pack with no files") {
    const TemporaryFolder data("extract");
    const TemporaryFolder out("extract_out");
    const std::string pack = data.write(u8"base.rkpk", pack_of({{.path = "a/b", .text = "text"}}));
    const ToolResult result = extract(pack, out.path());
    CHECK(result.exit_code == 0);
    CHECK(result.output == out.path() + ": 1 file, 4 bytes\n");
    CHECK(read(out.path() + "/a/b") == "text");

    const std::string none = data.write(u8"none.rkpk", pack_of({}));
    const std::string folder = data.path() + "/none";
    CHECK(extract(none, folder).exit_code == 0);
    CHECK(extract(none, folder).output == folder + ": 0 files, 0 bytes\n");
    CHECK(exists(folder));
}

TEST_CASE("extract writes all bytes of a large file") {
    const TemporaryFolder data("extract");
    std::string text;
    for (int number = 0; text.size() < 3'000'000; ++number) {
        text += std::to_string(number);
    }
    const std::string pack = data.write(u8"base.rkpk", pack_of({{.path = "a", .text = text}}));
    CHECK(extract(pack, data.path() + "/out").exit_code == 0);
    CHECK(read(data.path() + "/out/a") == text);
}

TEST_CASE("extract does not touch a folder that has a file") {
    const TemporaryFolder data("extract");
    const std::string pack = data.write(u8"base.rkpk", read_packs_file("version-1.rkpk"));
    write(data, "out/.hidden", "mine");
    const std::string folder = data.path() + "/out";
    const ToolResult result = extract(pack, folder);
    CHECK(result.exit_code == 1);
    CHECK(result.output.empty());
    CHECK(result.problems == "rakit-pack: " + folder +
                                 ": the folder is not empty\n"
                                 "rakit-pack: no file was extracted\n");
    CHECK(names_in(folder) == ".hidden");
}

TEST_CASE("extract gives a problem when it cannot make the folder") {
    const TemporaryFolder data("extract");
    const std::string pack = data.write(u8"base.rkpk", read_packs_file("version-1.rkpk"));
    const std::string file = data.write(u8"file", "mine");
    // With an empty name, the files must not go to the working folder.
    for (const std::string& folder : {file, file + "/out", std::string()}) {
        const ToolResult result = extract(pack, folder);
        CHECK(result.exit_code == 1);
        CHECK(result.output.empty());
        CHECK(result.problems.starts_with("rakit-pack: " + folder + ": cannot use the folder: "));
        CHECK(result.problems.ends_with("\nrakit-pack: no file was extracted\n"));
    }
    CHECK(read(file) == "mine");
    CHECK(names_in(data.path()) == "base.rkpk file");
    CHECK(!exists("B.txt"));
}

// The library reads such a pack, but Windows would open a device, change a
// name or put two files into one.
TEST_CASE("extract shows all paths that do not work on each system, and writes nothing") {
    const TemporaryFolder data("extract");
    const std::string pack = data.write(u8"base.rkpk", pack_of({
                                                           {.path = "A.txt", .text = "1"},
                                                           {.path = "a.txt", .text = "2"},
                                                           {.path = "end./b", .text = "3"},
                                                           {.path = "file", .text = "4"},
                                                           {.path = "file/b", .text = "5"},
                                                           {.path = "good", .text = "6"},
                                                           {.path = "nul.txt", .text = "7"},
                                                           {.path = "red\x1B[31m", .text = "8"},
                                                           {.path = "space ", .text = "9"},
                                                       }));
    const std::string folder = data.path() + "/out";
    const ToolResult result = extract(pack, folder);
    CHECK(result.exit_code == 1);
    CHECK(result.output.empty());
    CHECK(result.problems ==
          "rakit-pack: a.txt: differs from A.txt only in uppercase and lowercase letters\n"
          "rakit-pack: end.: the name ends with a dot\n"
          "rakit-pack: file: the name of a file and of a folder\n"
          "rakit-pack: nul.txt: the name is a device name of Windows\n"
          "rakit-pack: red\\x1B[31m: the name has a control character\n"
          "rakit-pack: space : the name ends with a space\n"
          "rakit-pack: no file was extracted\n");
    CHECK(!exists(folder));
}

TEST_CASE("extract writes the good files of a pack with a damaged one") {
    const TemporaryFolder data("extract");
    std::string bytes = read_packs_file("version-1.rkpk");
    bytes.at(192) = 'A';
    bytes.at(256) = 'a';
    const std::string pack = data.write(u8"base.rkpk", bytes);
    const std::string folder = data.path() + "/out";
    const ToolResult result = extract(pack, folder);
    CHECK(result.exit_code == 1);
    CHECK(result.output.empty());
    CHECK(result.problems == "rakit-pack: a.txt: the checksum is wrong\n"
                             "rakit-pack: a/b.txt: the checksum is wrong\n"
                             "rakit-pack: 2 of 9 files were not extracted\n");
    CHECK(!exists(folder + "/a.txt"));
    CHECK(!exists(folder + "/a/b.txt"));
    CHECK(read(folder + "/B.txt") == read_packs_file("version-1/B.txt"));
    CHECK(read(folder + "/text/lines.txt") == read_packs_file("version-1/text/lines.txt"));
}

// Windows and macOS compare more letters than the tool, so the two paths can
// be one file there. The second file must not replace the first.
TEST_CASE("extract never writes a file two times") {
    const TemporaryFolder data("extract");
    const std::string pack = data.write(
        u8"base.rkpk", pack_of({{.path = "Ä.txt", .text = "1"}, {.path = "ä.txt", .text = "2"}}));
    const std::string folder = data.path() + "/out";
    const ToolResult result = extract(pack, folder);
    CHECK(read(folder + "/Ä.txt") == "1");
    if (result.exit_code == 0) {
        CHECK(read(folder + "/ä.txt") == "2");
    } else {
        CHECK(result.problems.starts_with("rakit-pack: ä.txt: cannot write the file: "));
        CHECK(result.problems.ends_with("rakit-pack: 1 of 2 files were not extracted\n"));
    }
}

#ifndef _WIN32

// A limit for the size of a file stands for a full disk.
TEST_CASE("extract leaves no part of a file that it cannot write") {
    const TemporaryFolder data("extract");
    const std::string large(2'000'000, 'a');
    const std::string pack = data.write(
        u8"base.rkpk", pack_of({{.path = "a", .text = large}, {.path = "b", .text = "text"}}));
    // The system also sends a signal, which stops the program by default.
    // NOLINTNEXTLINE(misc-include-cleaner): POSIX adds SIGXFSZ to <csignal>.
    const auto old_action = std::signal(SIGXFSZ, SIG_IGN);
    rlimit old_limit{};
    REQUIRE(getrlimit(RLIMIT_FSIZE, &old_limit) == 0);
    rlimit limit = old_limit;
    limit.rlim_cur = 1'000'000;
    REQUIRE(setrlimit(RLIMIT_FSIZE, &limit) == 0);
    const ToolResult result = extract(pack, data.path() + "/out");
    REQUIRE(setrlimit(RLIMIT_FSIZE, &old_limit) == 0);
    static_cast<void>(std::signal(SIGXFSZ, old_action));
    CHECK(result.exit_code == 1);
    CHECK(result.problems.starts_with("rakit-pack: a: cannot write the file: "));
    CHECK(result.problems.ends_with("\nrakit-pack: 1 of 2 files were not extracted\n"));
    CHECK(names_in(data.path() + "/out") == "b");
}

TEST_CASE("extract gives a problem for a folder that it cannot write to") {
    if (geteuid() == 0) {
        // The root user can write to all folders.
        return;
    }
    const TemporaryFolder data("extract");
    const TemporaryFolder out("extract_out");
    const std::string pack = data.write(u8"base.rkpk", pack_of({{.path = "a", .text = "text"}}));
    REQUIRE(chmod(out.path().c_str(), S_IRUSR | S_IXUSR) == 0);
    const ToolResult result = extract(pack, out.path());
    CHECK(result.exit_code == 1);
    CHECK(result.problems.starts_with("rakit-pack: a: cannot write the file: "));
    CHECK(chmod(out.path().c_str(), S_IRWXU) == 0);
}

#endif
