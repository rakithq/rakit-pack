// Tests of `rakit-pack make` with real folders: the pack, the output and the
// exit code.
#include "core/error.hpp"
#include "core/host_file.hpp"
#include "make_command.hpp"
#include "rakit_pack.h"
#include "rakit_pack_desktop.h"
#include "rakit_test.hpp"
#include "stored_packs.hpp"
#include "temporary_folder.hpp"
#include "tool.hpp"

#include <algorithm>
#include <expected>
#include <filesystem>
#include <fstream>
#include <ios>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

#ifndef _WIN32
#include <sys/resource.h>
#include <sys/stat.h>
#include <unistd.h>

#include <csignal>
#endif

using rakit::pack::Error;
using rakit::pack::HostFile;
using rakit::pack::tool::check_pack;
using rakit::pack::tool::run_tool;
using rakit::pack::tool::ToolResult;
using rakit::test::read_file;
using rakit::test::read_packs_file;
using rakit::test::TemporaryFolder;

namespace {

std::filesystem::path native(std::string_view path) {
    return {std::u8string(path.begin(), path.end())};
}

// Writes a file of `folder`, and makes the folders above it.
void write(const TemporaryFolder& folder, std::string_view path, std::string_view text) {
    const std::filesystem::path file = native(folder.path()) / native(path);
    std::error_code ignored;
    std::filesystem::create_directories(file.parent_path(), ignored);
    std::ofstream(file, std::ios::binary) << text;
}

std::string read(const std::string& path) {
    return read_file(native(path));
}

// The names of all files and folders in `folder`, in byte order, with a space
// between them.
std::string names_in(const std::string& folder) {
    std::vector<std::string> names;
    std::error_code error;
    for (const auto& entry : std::filesystem::directory_iterator(native(folder), error)) {
        const std::u8string name = entry.path().filename().u8string();
        names.emplace_back(name.begin(), name.end());
    }
    std::ranges::sort(names);
    std::string text;
    for (const std::string& name : names) {
        text += text.empty() ? name : " " + name;
    }
    return text;
}

ToolResult make(const std::string& folder, const std::string& pack) {
    const std::vector<std::string> arguments{"make", folder, pack};
    return run_tool(arguments);
}

} // namespace

TEST_CASE("make gives the stored pack of the stored folder") {
    const TemporaryFolder out("make");
    const std::string pack = out.path() + "/base.rkpk";
    const ToolResult result = make(RAKIT_TEST_PACKS_DIR "/version-1", pack);
    CHECK(result.exit_code == 0);
    CHECK(result.output == pack + ": 9 files, 1284 bytes\n");
    CHECK(result.problems.empty());
    CHECK(read(pack) == read_packs_file("version-1.rkpk"));
    CHECK(names_in(out.path()) == "base.rkpk");
}

TEST_CASE("make replaces an old pack") {
    const TemporaryFolder data("make_data");
    const TemporaryFolder out("make_out");
    const std::string pack = out.path() + "/base.rkpk";
    write(out, "base.rkpk", "an old pack");
    write(data, "a.txt", "text");
    CHECK(make(data.path(), pack).exit_code == 0);
    CHECK(read(pack).starts_with("RKPK"));
    CHECK(names_in(out.path()) == "base.rkpk");
}

// A run that was stopped can leave its file, and another run can use it now.
TEST_CASE("make does not touch the temporary file of another run") {
    const TemporaryFolder data("make_data");
    const TemporaryFolder out("make_out");
    write(data, "a.txt", "text");
    write(out, ".rakit-pack-0.tmp", "another pack");
    CHECK(make(data.path(), out.path() + "/base.rkpk").exit_code == 0);
    CHECK(read(out.path() + "/.rakit-pack-0.tmp") == "another pack");
    CHECK(names_in(out.path()) == ".rakit-pack-0.tmp base.rkpk");
}

// Windows can refuse to replace an open file. The game must then still have a
// complete pack.
TEST_CASE("make gives the new pack or keeps the old one while a game has it open") {
    const TemporaryFolder data("make_data");
    const TemporaryFolder out("make_out");
    write(data, "a.txt", "text");
    const std::string pack = out.write(u8"base.rkpk", read_packs_file("version-1.rkpk"));
    rkpk_file_functions files{};
    files.struct_size = sizeof(files);
    REQUIRE(rkpk_desktop_files_get_functions(&files) == RKPK_OK);
    ToolResult result;
    {
        const auto open_pack = HostFile::open(files, pack);
        REQUIRE(open_pack.has_value());
        result = make(data.path(), pack);
    }
    const bool is_old = read(pack) == read_packs_file("version-1.rkpk");
    CHECK(is_old == (result.exit_code == 1));
    CHECK(is_old == result.problems.contains("cannot replace the old pack: "));
    CHECK(read(pack).starts_with("RKPK"));
    CHECK(names_in(out.path()) == "base.rkpk");
}

TEST_CASE("make takes names with letters that are not ASCII") {
    const TemporaryFolder data("make_data");
    const TemporaryFolder out("make_out");
    write(data, "menü/日本/ü.txt", "text");
    const std::string pack = out.path() + "/日本.rkpk";
    const ToolResult result = make(data.path() + "/menü", pack);
    CHECK(result.exit_code == 0);
    CHECK(result.output == pack + ": 1 file, 189 bytes\n");
    CHECK(read(pack).ends_with("日本/ü.txt"));
}

TEST_CASE("make of an empty folder gives a pack with no files") {
    const TemporaryFolder data("make_data");
    const TemporaryFolder out("make_out");
    const std::string pack = out.path() + "/base.rkpk";
    const ToolResult result = make(data.path(), pack);
    CHECK(result.exit_code == 0);
    CHECK(result.output == pack + ": 0 files, 64 bytes\n");
}

TEST_CASE("make ignores hidden names, packs and links to folders, and shows them") {
    const TemporaryFolder data("make_data");
    const TemporaryFolder out("make_out");
    write(data, "a.txt", "text");
    write(data, "sub/.hidden", "text");
    write(data, ".git/config", "text");
    write(data, "old.rkpk", "text");
    write(data, "other/OLD.RKPK", "text");
    write(data, "sub/dir.rkpk/a.txt", "text");
    write(data, "not.rkpk.txt", "text");
    std::error_code error;
    std::filesystem::create_directory_symlink(native(data.path()),
                                              native(data.path()) / "sub" / "loop", error);
    // Windows lets only some users make links.
    const std::string link = error ? "" : "ignored: sub/loop: a link to a folder\n";
    const std::string pack = out.path() + "/base.rkpk";
    const ToolResult result = make(data.path(), pack);
    CHECK(result.exit_code == 0);
    CHECK(result.output == "ignored: .git: the name starts with a dot\n"
                           "ignored: old.rkpk: the name ends with .rkpk\n"
                           "ignored: other/OLD.RKPK: the name ends with .rkpk\n"
                           "ignored: sub/.hidden: the name starts with a dot\n"
                           "ignored: sub/dir.rkpk: the name ends with .rkpk\n" +
                               link + pack + ": 2 files, 305 bytes\n");
    CHECK(result.problems.empty());
    CHECK(read(pack).ends_with("a.txtnot.rkpk.txt"));
}

TEST_CASE("make takes the file that a link points to") {
    const TemporaryFolder data("make_data");
    const TemporaryFolder out("make_out");
    const std::string target = out.write(u8"target.txt", "bytes of the target");
    std::error_code error;
    std::filesystem::create_symlink(native(target), native(data.path()) / "a.txt", error);
    if (error) {
        // Windows lets only some users make links.
        return;
    }
    const std::string pack = out.path() + "/base.rkpk";
    CHECK(make(data.path(), pack).exit_code == 0);
    CHECK(read(pack).contains("bytes of the target"));
}

// The second run must not put the first pack into the new one.
TEST_CASE("make ignores the pack itself when its name does not end with .rkpk") {
    const TemporaryFolder data("make_data");
    write(data, "a.txt", "text");
    const std::string pack = data.path() + "/game.pak";
    REQUIRE(make(data.path(), pack).exit_code == 0);
    const std::string first = read(pack);
    const ToolResult second = make(data.path(), pack);
    CHECK(second.exit_code == 0);
    CHECK(second.output == "ignored: game.pak: the pack itself\n" + pack + ": 1 file, 181 bytes\n");
    CHECK(read(pack) == first);
}

// With a mistake in the command line, the pack has the name of a game file.
TEST_CASE("make does not replace a file of the folder that is not a pack") {
    const TemporaryFolder data("make_data");
    write(data, "a.txt", "text");
    write(data, "level.txt", "the only copy");
    const ToolResult result = make(data.path(), data.path() + "/level.txt");
    CHECK(result.exit_code == 1);
    CHECK(result.problems == "rakit-pack: level.txt: the pack would replace this file\n"
                             "rakit-pack: no pack was made\n");
    CHECK(read(data.path() + "/level.txt") == "the only copy");
    CHECK(names_in(data.path()) == "a.txt level.txt");
}

TEST_CASE("make gives a problem for a folder that is not there") {
    const TemporaryFolder out("make_out");
    const std::string folder = out.path() + "/none";
    const ToolResult result = make(folder, out.path() + "/base.rkpk");
    CHECK(result.exit_code == 1);
    CHECK(result.output.empty());
    CHECK(result.problems.starts_with("rakit-pack: " + folder + ": cannot read the folder: "));
    CHECK(result.problems.ends_with("\nrakit-pack: no pack was made\n"));
    CHECK(names_in(out.path()).empty());

    const std::string file = out.write(u8"a.txt", "text");
    CHECK(make(file, out.path() + "/base.rkpk").exit_code == 1);
    CHECK(make("", out.path() + "/base.rkpk").exit_code == 1);
    CHECK(names_in(out.path()) == "a.txt");
}

// The library has a limit for the place of a source.
TEST_CASE("make gives a problem for a folder with a too long name") {
    const TemporaryFolder out("make_out");
    const std::string folder(4097, 'a');
    const ToolResult result = make(folder, out.path() + "/base.rkpk");
    CHECK(result.exit_code == 1);
    CHECK(result.problems == "rakit-pack: " + folder +
                                 ": the full name of the folder is longer than 4096 bytes\n"
                                 "rakit-pack: no pack was made\n");
    CHECK(names_in(out.path()).empty());
}

TEST_CASE("make gives a problem when it cannot write the pack") {
    const TemporaryFolder data("make_data");
    const TemporaryFolder out("make_out");
    write(data, "a.txt", "text");
    const ToolResult no_folder = make(data.path(), out.path() + "/none/base.rkpk");
    CHECK(no_folder.exit_code == 1);
    CHECK(no_folder.problems.starts_with("rakit-pack: " + out.path() +
                                         "/none/base.rkpk: cannot write the pack: "));
    CHECK(no_folder.problems.ends_with("\nrakit-pack: no pack was made\n"));

    // A folder is in the place of the pack.
    write(out, "base.rkpk/a.txt", "text");
    const ToolResult no_place = make(data.path(), out.path() + "/base.rkpk");
    CHECK(no_place.exit_code == 1);
    CHECK(
        no_place.problems.contains("/base.rkpk: the pack cannot replace this, it is not a file\n"));
    CHECK(names_in(out.path()) == "base.rkpk");
    CHECK(read(out.path() + "/base.rkpk/a.txt") == "text");
    CHECK(make(data.path(), "").exit_code == 1);
}

#ifndef _WIN32

TEST_CASE("make shows all bad names and keeps the old pack") {
    const TemporaryFolder data("make_data");
    const TemporaryFolder out("make_out");
    write(out, "base.rkpk", "an old pack");
    write(data, "a?.txt", "text");
    write(data, "aux/a.txt", "text");
    std::error_code error;
    std::filesystem::create_symlink("none.txt", native(data.path()) / "broken", error);
    REQUIRE(!error);
    write(data, "end./a.txt", "text");
    write(data, "good.txt", "text");
    write(data, ".hidden", "text");
    write(data, "red\x1B[31m", "text");
    const ToolResult result = make(data.path(), out.path() + "/base.rkpk");
    CHECK(result.exit_code == 1);
    CHECK(result.output == "ignored: .hidden: the name starts with a dot\n");
    // A name must not send commands to the terminal.
    CHECK(result.problems == "rakit-pack: a?.txt: the name has the character ?\n"
                             "rakit-pack: aux: the name is a device name of Windows\n"
                             "rakit-pack: broken: a link to a file that is not there\n"
                             "rakit-pack: end.: the name ends with a dot\n"
                             "rakit-pack: red\\x1B[31m: the name has a control character\n"
                             "rakit-pack: no pack was made\n");
    CHECK(read(out.path() + "/base.rkpk") == "an old pack");
    CHECK(names_in(out.path()) == "base.rkpk");
}

// A "\" is a normal letter in a name here, but the library takes it as the end
// of a folder of Windows.
TEST_CASE("make reads the files of a folder with a name that ends with a backslash") {
    const TemporaryFolder data("make_data");
    const TemporaryFolder out("make_out");
    write(data, "folder\\/a.txt", "right");
    write(data, "folder\\a.txt", "wrong");
    const std::string pack = out.path() + "/base.rkpk";
    CHECK(make(data.path() + "/folder\\", pack).exit_code == 0);
    CHECK(read(pack).contains("right"));
}

TEST_CASE("make replaces the pack that a link points to, and keeps the link") {
    const TemporaryFolder data("make_data");
    const TemporaryFolder out("make_out");
    write(data, "a.txt", "text");
    write(out, "real/base.rkpk", "an old pack");
    const std::string link = out.path() + "/link.rkpk";
    std::error_code error;
    std::filesystem::create_symlink("real/base.rkpk", native(link), error);
    REQUIRE(!error);
    CHECK(make(data.path(), link).exit_code == 0);
    CHECK(std::filesystem::is_symlink(native(link), error));
    CHECK(read(out.path() + "/real/base.rkpk").starts_with("RKPK"));
    CHECK(names_in(out.path()) == "link.rkpk real");
    CHECK(names_in(out.path() + "/real") == "base.rkpk");
}

TEST_CASE("make does not replace a pipe") {
    const TemporaryFolder data("make_data");
    const TemporaryFolder out("make_out");
    write(data, "a.txt", "text");
    const std::string pipe = out.path() + "/pipe";
    REQUIRE(mkfifo(pipe.c_str(), S_IRUSR | S_IWUSR) == 0);
    CHECK(make(data.path(), pipe).exit_code == 1);
    std::error_code error;
    CHECK(std::filesystem::is_fifo(native(pipe), error));
}

// A limit for the size of a file stands for a full disk.
TEST_CASE("make keeps the old pack when a write fails") {
    const TemporaryFolder data("make_data");
    const TemporaryFolder out("make_out");
    write(out, "base.rkpk", "an old pack");
    write(data, "a.txt", std::string(200'000, 'a'));
    write(data, "b.txt", "text");
    // The system also sends a signal, which stops the program by default.
    // NOLINTNEXTLINE(misc-include-cleaner): POSIX adds SIGXFSZ to <csignal>.
    const auto old_action = std::signal(SIGXFSZ, SIG_IGN);
    rlimit old_limit{};
    REQUIRE(getrlimit(RLIMIT_FSIZE, &old_limit) == 0);
    rlimit limit = old_limit;
    limit.rlim_cur = 100'000;
    REQUIRE(setrlimit(RLIMIT_FSIZE, &limit) == 0);
    const ToolResult result = make(data.path(), out.path() + "/base.rkpk");
    REQUIRE(setrlimit(RLIMIT_FSIZE, &old_limit) == 0);
    static_cast<void>(std::signal(SIGXFSZ, old_action));
    CHECK(result.exit_code == 1);
    CHECK(result.problems.contains("/base.rkpk: cannot write the pack: "));
    CHECK(read(out.path() + "/base.rkpk") == "an old pack");
    CHECK(names_in(out.path()) == "base.rkpk");
}

TEST_CASE("make refuses a pipe and a link that leads to no file") {
    const TemporaryFolder data("make_data");
    const TemporaryFolder out("make_out");
    std::error_code error;
    std::filesystem::create_symlink("none.txt", native(data.path()) / "link", error);
    REQUIRE(!error);
    std::filesystem::create_symlink("loop", native(data.path()) / "loop", error);
    REQUIRE(!error);
    REQUIRE(mkfifo((data.path() + "/pipe").c_str(), S_IRUSR | S_IWUSR) == 0);
    const ToolResult result = make(data.path(), out.path() + "/base.rkpk");
    CHECK(result.exit_code == 1);
    const std::string no_status =
        std::make_error_code(std::errc::too_many_symbolic_link_levels).message();
    CHECK(result.problems == "rakit-pack: link: a link to a file that is not there\n"
                             "rakit-pack: loop: cannot read the file: " +
                                 no_status +
                                 "\n"
                                 "rakit-pack: pipe: not a file or a folder\n"
                                 "rakit-pack: no pack was made\n");
    CHECK(names_in(out.path()).empty());
}

TEST_CASE("make keeps the old pack when it cannot read a file or a folder") {
    if (geteuid() == 0) {
        // The root user can read all files.
        return;
    }
    const TemporaryFolder data("make_data");
    const TemporaryFolder out("make_out");
    write(out, "base.rkpk", "an old pack");
    write(data, "a.txt", "text");
    write(data, "locked.txt", "text");
    REQUIRE(chmod((data.path() + "/locked.txt").c_str(), 0) == 0);
    const ToolResult file = make(data.path(), out.path() + "/base.rkpk");
    CHECK(file.exit_code == 1);
    CHECK(file.problems == "rakit-pack: locked.txt: cannot read the file\n"
                           "rakit-pack: no pack was made\n");

    write(data, "sub/a.txt", "text");
    REQUIRE(chmod((data.path() + "/sub").c_str(), 0) == 0);
    const ToolResult folder = make(data.path(), out.path() + "/base.rkpk");
    CHECK(folder.exit_code == 1);
    CHECK(folder.problems.starts_with("rakit-pack: sub: cannot read the folder: "));
    CHECK(chmod((data.path() + "/sub").c_str(), S_IRWXU) == 0);

    CHECK(read(out.path() + "/base.rkpk") == "an old pack");
    CHECK(names_in(out.path()) == "base.rkpk");
}

#endif

// `make` does this check with each new pack before it replaces the old one.
TEST_CASE("the check of a new pack finds wrong bytes") {
    const TemporaryFolder out("make_out");
    const std::string good = read_packs_file("version-1.rkpk");
    const std::vector<std::string> files{"B.txt", "empty.bin", "text/lines.txt"};
    CHECK(check_pack(native(out.write(u8"good", good)), files).has_value());

    std::string wrong_file = good;
    // The first byte of B.txt.
    wrong_file[64] = static_cast<char>(wrong_file[64] + 1);
    CHECK(check_pack(native(out.write(u8"file", wrong_file)), files) ==
          std::unexpected(Error::checksum));

    const std::string half = good.substr(0, good.size() / 2);
    CHECK(check_pack(native(out.write(u8"half", half)), files) ==
          std::unexpected(Error::invalid_pack));

    const std::vector<std::string> missing{"none.txt"};
    CHECK(check_pack(native(out.write(u8"missing", good)), missing) ==
          std::unexpected(Error::not_found));
}

// A user can make the pack in the folder with its files. The check must read the
// pack, and not the files next to it.
TEST_CASE("the check of a new pack does not take the loose files next to it") {
    const TemporaryFolder folder("make_check_loose");
    std::string pack = read_packs_file("version-1.rkpk");
    // A byte of "a.txt".
    pack.at(192) = 'A';
    write(folder, "base.rkpk", pack);
    write(folder, "a.txt", "a.txt comes before a/b.txt.\n");
    const std::vector<std::string> files{"a.txt"};

    CHECK(check_pack(native(folder.path() + "/base.rkpk"), files) ==
          std::unexpected(Error::checksum));
}

TEST_CASE("a wrong command line gives the exit code 2 and the usage") {
    const std::vector<std::vector<std::string>> command_lines{
        {}, {"make"}, {"make", "folder"}, {"make", "folder", "pack", "more"}, {"pack", "a", "b"},
    };
    for (const std::vector<std::string>& arguments : command_lines) {
        const ToolResult result = run_tool(arguments);
        CHECK(result.exit_code == 2);
        CHECK(result.output.empty());
        CHECK(result.problems == "usage: rakit-pack make <folder> <pack>\n");
    }
}
