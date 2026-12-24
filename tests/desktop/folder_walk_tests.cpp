// Tests of the list function of the desktop file functions, with real files in a
// new folder.
#include "desktop_files.hpp"
#include "made_pack.hpp"
#include "rakit_pack.h"
#include "rakit_test.hpp"
#include "temporary_folder.hpp"
#include "test_host.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdio>
#include <filesystem>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <cstdint>
#include <cstdlib>
#else
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include <climits> // IWYU pragma: keep (PATH_MAX)
#endif

using rakit::test::desktop_functions;
using rakit::test::Listed;
using rakit::test::make_pack;
using rakit::test::open_file_level;
using rakit::test::TemporaryFolder;
using rakit::test::TestHost;

namespace {

using Paths = std::vector<std::string>;

std::filesystem::path native(std::string_view utf8) {
    return {std::u8string(utf8.begin(), utf8.end())};
}

void create_folders(const std::string& place) {
    std::error_code error;
    std::filesystem::create_directories(native(place), error);
    CHECK(!error);
}

// Makes a link to a file or a folder. Gives false, with a note, when the program
// cannot make one: Windows needs a permission for it.
bool has_link(const std::error_code& error) {
    if (error) {
        std::printf("note: the system makes no link (%s), so there is no test\n",
                    error.message().c_str());
    }
    return !error;
}

bool link_file(const std::string& target, const std::string& link) {
    std::error_code error;
    std::filesystem::create_symlink(native(target), native(link), error);
    return has_link(error);
}

bool link_folder(const std::string& target, const std::string& link) {
    std::error_code error;
    std::filesystem::create_directory_symlink(native(target), native(link), error);
    return has_link(error);
}

// The list of the folder at `place`, sorted, because the walk has no order.
Listed walk(std::string_view place) {
    const rkpk_file_functions functions = desktop_functions();
    Listed listed;
    listed.result = functions.list(
        functions.user_data, place.data(), place.size(),
        [](void* user_data, const char* path, std::size_t length) -> rkpk_list_action {
            static_cast<Listed*>(user_data)->paths.emplace_back(path, length);
            return RKPK_LIST_CONTINUE;
        },
        &listed);
    std::ranges::sort(listed.paths);
    return listed;
}

} // namespace

TEST_CASE("desktop list gives the files of a folder and of its subfolders") {
    const TemporaryFolder folder("walk_files");
    create_folders(folder.path() + "/menü/ñ 日本 😀");
    create_folders(folder.path() + "/empty/also empty");
    static_cast<void>(folder.write(u8"a.txt", "text"));
    static_cast<void>(folder.write(u8".hidden", ""));
    static_cast<void>(folder.write(u8"menü/b.txt", ""));
    static_cast<void>(folder.write(u8"menü/ñ 日本 😀/ü.txt", ""));

    const Paths expected{".hidden", "a.txt", "menü/b.txt", "menü/ñ 日本 😀/ü.txt"};
    CHECK(walk(folder.path()).result == RKPK_OK);
    CHECK(walk(folder.path()).paths == expected);
    CHECK(walk(folder.path() + "/").paths == expected);
    CHECK(walk(folder.path() + "/menü").paths == Paths({"b.txt", "ñ 日本 😀/ü.txt"}));
    CHECK(walk(folder.path() + "/empty").result == RKPK_OK);
    CHECK(walk(folder.path() + "/empty").paths.empty());
}

TEST_CASE("desktop list gives not found when no folder is at the place") {
    const TemporaryFolder folder("walk_missing");
    static_cast<void>(folder.write(u8"a.txt", "text"));

    for (const std::string_view name : {"/missing", "/missing/b", "/a.txt", "/a.txt/b"}) {
        CHECK(walk(folder.path() + std::string(name)).result == RKPK_ERROR_NOT_FOUND);
        CHECK(walk(folder.path() + std::string(name)).paths.empty());
    }
    // Longer than a name can be in the usual file systems.
    CHECK(walk(folder.path() + "/" + std::string(1000, 'a')).result == RKPK_ERROR_NOT_FOUND);
}

TEST_CASE("desktop list gives a read error for a place with a zero byte") {
    const TemporaryFolder folder("walk_zero_byte");
    static_cast<void>(folder.write(u8"a.txt", "text"));

    CHECK(walk(folder.path() + std::string("\0b", 2)).result == RKPK_ERROR_FILE_READ);
}

// A pack with no folder in its place is in the working folder.
TEST_CASE("desktop list takes an empty place as the working folder") {
    const TemporaryFolder folder("walk_working");
    create_folders(folder.path() + "/sound");
    static_cast<void>(folder.write(u8"sound/a.wav", ""));
    std::error_code error;
    const std::filesystem::path before = std::filesystem::current_path(error);
    REQUIRE(!error);
    std::filesystem::current_path(native(folder.path()), error);
    CHECK(!error);
    const Listed listed = walk("");
    const Listed below = walk("sound");
    std::filesystem::current_path(before, error);
    REQUIRE(!error);

    CHECK(listed.result == RKPK_OK);
    CHECK(listed.paths == Paths({"sound/a.wav"}));
    CHECK(below.paths == Paths({"a.wav"}));
}

TEST_CASE("desktop list stops when the callback says so, and leaves no folder open") {
    const TemporaryFolder folder("walk_stop");
    for (const std::string_view name : {"/a", "/b", "/c"}) {
        create_folders(folder.path() + std::string(name));
    }
    static_cast<void>(folder.write(u8"a/1.txt", ""));
    static_cast<void>(folder.write(u8"a/2.txt", ""));
    static_cast<void>(folder.write(u8"b/1.txt", ""));
    static_cast<void>(folder.write(u8"c/1.txt", ""));
    const rkpk_file_functions functions = desktop_functions();
    const std::string place = folder.path();
    constexpr int rounds = 200;
    const std::size_t before = open_file_level();
    int calls = 0;
    int wrong_results = 0;
    for (int round = 0; round < rounds; ++round) {
        const rkpk_result result = functions.list(
            functions.user_data, place.data(), place.size(),
            [](void* user_data, const char* /*path*/, std::size_t /*length*/) -> rkpk_list_action {
                ++*static_cast<int*>(user_data);
                return RKPK_LIST_STOP;
            },
            &calls);
        wrong_results += result == RKPK_OK ? 0 : 1;
    }

    CHECK(calls == rounds);
    CHECK(wrong_results == 0);
    // Other parts of the program can open or close a few files at the same time.
    CHECK(open_file_level() < before + (rounds / 2));
}

// Another program can delete a folder while the walk runs.
TEST_CASE("desktop list goes on when a subfolder goes away") {
    const TemporaryFolder folder("walk_deleted");
    create_folders(folder.path() + "/sub/deep");
    static_cast<void>(folder.write(u8"a.txt", ""));
    static_cast<void>(folder.write(u8"sub/deep/b.txt", ""));
    const rkpk_file_functions functions = desktop_functions();
    const std::string place = folder.path();
    std::string sub = place + "/sub";

    // The walk reads all of a folder before it goes into the subfolders.
    const rkpk_result result = functions.list(
        functions.user_data, place.data(), place.size(),
        [](void* user_data, const char* path, std::size_t length) -> rkpk_list_action {
            CHECK(std::string_view(path, length) == "a.txt");
            std::error_code error;
            std::filesystem::remove_all(native(*static_cast<const std::string*>(user_data)), error);
            CHECK(!error);
            return RKPK_LIST_CONTINUE;
        },
        &sub);

    CHECK(result == RKPK_OK);
}

// A link to a folder can lead back to a folder above it, and the walk would then
// not end.
TEST_CASE("desktop list does not go into a link to a folder") {
    const TemporaryFolder folder("walk_folder_link");
    const TemporaryFolder other("walk_folder_link_target");
    create_folders(folder.path() + "/sub");
    static_cast<void>(folder.write(u8"sub/a.txt", ""));
    static_cast<void>(other.write(u8"b.txt", ""));
    if (!link_folder(folder.path(), folder.path() + "/sub/up") ||
        !link_folder(other.path(), folder.path() + "/other")) {
        return;
    }

    CHECK(walk(folder.path()).result == RKPK_OK);
    CHECK(walk(folder.path()).paths == Paths({"sub/a.txt"}));
    // The game names the link itself, so it means the folder behind it.
    CHECK(walk(folder.path() + "/other").paths == Paths({"b.txt"}));
    CHECK(walk(folder.path() + "/sub/up/sub").paths == Paths({"a.txt"}));
}

TEST_CASE("desktop list gives a link to a file, but not a broken link") {
    const TemporaryFolder folder("walk_file_link");
    const TemporaryFolder other("walk_file_link_target");
    const std::string target = other.write(u8"a.txt", "text");
    create_folders(folder.path() + "/sub");
    if (!link_file(target, folder.path() + "/sub/link.txt") ||
        !link_file(other.path() + "/missing.txt", folder.path() + "/broken.txt") ||
        !link_file(target + "/b", folder.path() + "/below a file.txt") ||
        !link_file(folder.path() + "/itself.txt", folder.path() + "/itself.txt")) {
        return;
    }

    CHECK(walk(folder.path()).result == RKPK_OK);
    CHECK(walk(folder.path()).paths == Paths({"sub/link.txt"}));
}

#ifndef _WIN32
// An open of these gives no file, so a listed one could not load.
TEST_CASE("desktop list does not give a pipe or a link to one") {
    const TemporaryFolder folder("walk_pipe");
    static_cast<void>(folder.write(u8"a.txt", ""));
    REQUIRE(mkfifo((folder.path() + "/pipe").c_str(), 0600) == 0);
    REQUIRE(symlink("pipe", (folder.path() + "/link").c_str()) == 0);

    CHECK(walk(folder.path()).paths == Paths({"a.txt"}));
}

TEST_CASE("desktop list gives a read error for a folder with no permission") {
    if (geteuid() == 0) {
        std::printf("note: the root user can read each folder, so there is no test\n");
        return;
    }
    const TemporaryFolder folder("walk_permission");
    const TemporaryFolder other("walk_permission_link");
    const std::string locked = folder.path() + "/sub/locked";
    create_folders(locked);
    static_cast<void>(folder.write(u8"sub/locked/a.txt", ""));
    REQUIRE(symlink((locked + "/a.txt").c_str(), (other.path() + "/link.txt").c_str()) == 0);
    REQUIRE(chmod(locked.c_str(), 0) == 0);

    CHECK(walk(locked).result == RKPK_ERROR_FILE_READ);
    CHECK(walk(folder.path()).result == RKPK_ERROR_FILE_READ);
    // The system does not say if this link leads to a file.
    CHECK(walk(other.path()).result == RKPK_ERROR_FILE_READ);
    // The end of the test removes the folder, and must look into it.
    CHECK(chmod(locked.c_str(), 0700) == 0);
    CHECK(walk(other.path()).paths == Paths({"link.txt"}));
}

TEST_CASE("desktop list gives a file with no read permission") {
    const TemporaryFolder folder("walk_file_permission");
    REQUIRE(chmod(folder.write(u8"locked.txt", "").c_str(), 0) == 0);

    CHECK(walk(folder.path()).paths == Paths({"locked.txt"}));
}
#endif

#ifdef __linux__
namespace {

// Goes into new folders below `place` until the path from there has `size` bytes.
// Gives that path.
std::string create_deep_folder(const std::string& place, std::size_t size) {
    std::string path;
    while (path.size() < size) {
        path += path.empty() ? "" : "/";
        path += std::string(std::min<std::size_t>(200, size - path.size()), 'd');
    }
    create_folders(place + "/" + path);
    return path;
}

} // namespace

// macOS and Windows cannot have such long paths in all folders.
TEST_CASE("desktop list does not go deeper than the longest path") {
    if (geteuid() == 0) {
        std::printf("note: the root user can read each folder, so there is no test\n");
        return;
    }
    // A file in this folder has a path of at least 1,025 bytes, and in the other one
    // of 1,024.
    const TemporaryFolder folder("walk_deep");
    const std::string locked = folder.path() + "/" + create_deep_folder(folder.path(), 1023);
    REQUIRE(chmod(locked.c_str(), 0) == 0);
    const TemporaryFolder other("walk_less_deep");
    const std::string deep = create_deep_folder(other.path(), 1022);
    static_cast<void>(other.write(std::u8string(deep.begin(), deep.end()) + u8"/a", ""));

    // The walk would find the folder with no permission.
    CHECK(walk(folder.path()).result == RKPK_OK);
    CHECK(chmod(locked.c_str(), 0700) == 0);
    CHECK(walk(other.path()).paths == Paths({deep + "/a"}));
}

// The system refuses a longer place at an open, so such a file could not load.
TEST_CASE("desktop list does not give a file whose place is too long for the system") {
    const TemporaryFolder folder("walk_long_place");
    // With the place of the folder, a name of one byte fits, and one of two does not.
    // NOLINTNEXTLINE(misc-include-cleaner): <climits> gives PATH_MAX.
    const std::size_t rest = PATH_MAX - 1 - folder.path().size() - 1 - 2;
    const std::string place = folder.path() + "/" + create_deep_folder(folder.path(), rest);
    const int directory = open(place.c_str(), O_RDONLY | O_DIRECTORY | O_CLOEXEC);
    REQUIRE(directory >= 0);
    for (const char* name : {"a", "bb"}) {
        const int file = openat(directory, name, O_WRONLY | O_CREAT | O_CLOEXEC, 0600);
        CHECK(file >= 0);
        close(file);
    }
    close(directory);

    CHECK(walk(place).result == RKPK_OK);
    CHECK(walk(place).paths == Paths({"a"}));
}
#endif

#ifdef _WIN32
namespace {

// The path with the prefix that lets Windows take each length.
std::wstring long_name(const std::string& place) {
    return LR"(\\?\)" + native(place).make_preferred().wstring();
}

void write_empty_file(const std::wstring& name) {
    HANDLE file = CreateFileW(name.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW,
                              FILE_ATTRIBUTE_NORMAL, nullptr);
    CHECK(file != INVALID_HANDLE_VALUE);
    CloseHandle(file);
}

bool can_open(const std::string& place) {
    const rkpk_file_functions functions = desktop_functions();
    void* file = nullptr;
    std::uint64_t size = 0;
    if (functions.open(functions.user_data, place.data(), place.size(), &file, &size) != RKPK_OK) {
        return false;
    }
    functions.close(functions.user_data, file);
    return true;
}

} // namespace

// Each user can make a junction, but a symbolic link needs a permission.
TEST_CASE("desktop list does not go into a junction") {
    const TemporaryFolder folder("walk_junction");
    const TemporaryFolder other("walk_junction_target");
    static_cast<void>(folder.write(u8"a.txt", ""));
    static_cast<void>(other.write(u8"b.txt", ""));
    const std::wstring link = native(folder.path() + "/link").make_preferred().wstring();
    const std::wstring target = native(other.path()).make_preferred().wstring();
    const std::wstring command = L"mklink /J \"" + link + L"\" \"" + target + L"\" >NUL";
    REQUIRE(_wsystem(command.c_str()) == 0);

    CHECK(walk(folder.path()).result == RKPK_OK);
    CHECK(walk(folder.path()).paths == Paths({"a.txt"}));
    CHECK(walk(folder.path() + "/link").paths == Paths({"b.txt"}));
    CHECK(RemoveDirectoryW(link.c_str()) != 0);
}

// Windows does not check its names, so one can have half of a surrogate pair. It
// has no UTF-8 form.
TEST_CASE("desktop list leaves out a name that is not valid UTF-16") {
    const TemporaryFolder folder("walk_surrogate");
    static_cast<void>(folder.write(u8"a.txt", ""));
    const std::wstring half(1, wchar_t{0xD800});
    write_empty_file(long_name(folder.path() + "/half ") + half);
    REQUIRE(CreateDirectoryW((long_name(folder.path() + "/folder ") + half).c_str(), nullptr) != 0);
    write_empty_file(long_name(folder.path() + "/folder ") + half + LR"(\b.txt)");

    CHECK(walk(folder.path()).result == RKPK_OK);
    CHECK(walk(folder.path()).paths == Paths({"a.txt"}));
    CHECK(DeleteFileW((long_name(folder.path() + "/folder ") + half + LR"(\b.txt)").c_str()) != 0);
    CHECK(RemoveDirectoryW((long_name(folder.path() + "/folder ") + half).c_str()) != 0);
    CHECK(DeleteFileW((long_name(folder.path() + "/half ") + half).c_str()) != 0);
}

// The settings of the system decide if a place of 260 characters opens. With the
// prefix, each length does.
TEST_CASE("desktop list gives a file with a long place when it opens") {
    const TemporaryFolder folder("walk_long");
    const std::string base = folder.path() + "/" + std::string(230 - folder.path().size(), 'd');
    const std::string sub = base + "/" + std::string(100, 's');
    const std::string name = std::string(60, 'n') + ".txt";
    REQUIRE(CreateDirectoryW(long_name(base).c_str(), nullptr) != 0);
    REQUIRE(CreateDirectoryW(long_name(sub).c_str(), nullptr) != 0);
    write_empty_file(long_name(base + "/a.txt"));
    write_empty_file(long_name(base + "/" + name));
    write_empty_file(long_name(sub + "/b.txt"));

    const Paths all{"a.txt", name, std::string(100, 's') + "/b.txt"};
    const Listed prefixed = walk(R"(\\?\)" + base);
    CHECK(prefixed.result == RKPK_OK);
    CHECK(prefixed.paths == all);
    CHECK(can_open(R"(\\?\)" + base + "/" + name));

    Paths expected;
    for (const std::string& path : all) {
        if (can_open(base + "/" + path)) {
            expected.push_back(path);
        }
    }
    CHECK(walk(base).result == RKPK_OK);
    CHECK(walk(base).paths == expected);
    CHECK(!expected.empty());

    // The end of the test removes the folder, but not such long names.
    CHECK(DeleteFileW(long_name(sub + "/b.txt").c_str()) != 0);
    CHECK(DeleteFileW(long_name(base + "/" + name).c_str()) != 0);
    CHECK(RemoveDirectoryW(long_name(sub).c_str()) != 0);
}

// Windows counts the working folder too, also when the place does not have it.
TEST_CASE("desktop list gives a file at a place in a long working folder when it opens") {
    const TemporaryFolder folder("walk_long_working");
    const std::string base = folder.path() + "/" + std::string(200 - folder.path().size(), 'd');
    const std::string name = std::string(80, 'n') + ".txt";
    create_folders(base + "/sub");
    for (const std::string& path : {std::string("/a.txt"), "/" + name, "/sub/" + name}) {
        write_empty_file(long_name(base + path));
    }
    std::error_code error;
    const std::filesystem::path before = std::filesystem::current_path(error);
    REQUIRE(!error);
    std::filesystem::current_path(native(base), error);
    CHECK(!error);
    const Listed all = walk("");
    const Listed sub = walk("sub");
    Paths expected{"a.txt"};
    if (can_open(name)) {
        expected.push_back(name);
        expected.push_back("sub/" + name);
    }
    const bool sub_opens = can_open("sub/" + name);
    std::filesystem::current_path(before, error);
    REQUIRE(!error);

    CHECK(all.result == RKPK_OK);
    CHECK(all.paths == expected);
    CHECK(sub.result == RKPK_OK);
    CHECK(sub.paths == (sub_opens ? Paths{name} : Paths{}));
    // The end of the test removes the folder, but not such long names.
    CHECK(DeleteFileW(long_name(base + "/" + name).c_str()) != 0);
    CHECK(DeleteFileW(long_name(base + "/sub/" + name).c_str()) != 0);
}
#endif

TEST_CASE("list gives the files that the desktop file functions can load") {
    const TemporaryFolder game("walk_game");
    const TemporaryFolder mods("walk_mods");
    create_folders(game.path() + "/data/menü");
    create_folders(mods.path() + "/data");
    const std::string base =
        game.write(u8"base.rkpk",
                   make_pack({{"data/a-b.txt", "pack"}, {"data/a.txt", "pack"}, {"z.txt", ""}}));
    static_cast<void>(game.write(u8"data/a.txt", "loose"));
    static_cast<void>(game.write(u8"data/menü/ñ.txt", "loose"));
    static_cast<void>(mods.write(u8"data/a.txt", "mod"));
    TestHost host;
    host.functions = desktop_functions();
    REQUIRE(host.create() == RKPK_OK);
    REQUIRE(host.add_pack(base) != 0);
    REQUIRE(host.add_folder(mods.path(), "data/mods") != 0);

    const Listed listed = host.list("data");
    CHECK(listed.result == RKPK_OK);
    CHECK(listed.paths ==
          Paths({"/data/a-b.txt", "/data/a.txt", "/data/menü/ñ.txt", "/data/mods/data/a.txt"}));
    std::string text;
    for (const std::string& path : listed.paths) {
        text += host.load(path).text + " ";
    }
    CHECK(text == "pack loose loose mod ");
}
