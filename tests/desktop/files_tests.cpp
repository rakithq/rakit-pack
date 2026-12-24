// Tests of the desktop file functions, with real files in a new folder.
#include "made_pack.hpp"
#include "rakit_pack.h"
#include "rakit_pack_desktop.h"
#include "rakit_test.hpp"
#include "temporary_folder.hpp"
#include "test_host.hpp"

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <initializer_list>
#include <ios>
#include <limits>
#include <string>
#include <string_view>
#include <system_error>
#include <thread>
#include <utility>
#include <vector>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <winioctl.h>
#else
#include <sys/stat.h>
#include <unistd.h>
#endif

using rakit::test::make_pack;
using rakit::test::TemporaryFolder;
using rakit::test::TestHost;

namespace {

rkpk_file_functions desktop_functions() {
    rkpk_file_functions functions{};
    functions.struct_size = sizeof(functions);
    CHECK(rkpk_desktop_files_get_functions(&functions) == RKPK_OK);
    return functions;
}

// A context that reads `folder` through the desktop file functions.
class DesktopHost {
  public:
    explicit DesktopHost(const TemporaryFolder& folder) {
        host_.functions = desktop_functions();
        CHECK(host_.create() == RKPK_OK);
        CHECK(host_.add_folder(folder.path()) != 0);
    }
    [[nodiscard]] std::string text(std::string_view path) const { return host_.load(path).text; }
    [[nodiscard]] rkpk_result result(std::string_view path) const {
        return host_.load(path).result;
    }

  private:
    TestHost host_;
};

// A context with one pack in `folder` that has a file with the text "pack" at
// `path`.
class DesktopPackHost {
  public:
    DesktopPackHost(const TemporaryFolder& folder, std::string_view path) : path_(path) {
        const std::string place = folder.write(u8"base.rkpk", make_pack({{path, "pack"}}));
        host_.functions = desktop_functions();
        CHECK(host_.create() == RKPK_OK);
        CHECK(host_.add_pack(place) != 0);
    }
    [[nodiscard]] std::string text() const { return host_.load(path_).text; }
    [[nodiscard]] rkpk_result result() const { return host_.load(path_).result; }

  private:
    std::string path_;
    TestHost host_;
};

void create_folder(const TemporaryFolder& folder, std::u8string_view name) {
    const std::string path = folder.path();
    std::error_code error;
    std::filesystem::create_directory(
        std::filesystem::path(std::u8string(path.begin(), path.end())) / name, error);
    CHECK(!error);
}

// The path of the operating system for a UTF-8 text.
std::filesystem::path native_path(std::string_view utf8) {
    return {std::u8string(utf8.begin(), utf8.end())};
}

// Writes a file with a hole between the texts at the given positions, so that a
// large file takes almost no space on the disk. Gives its place.
std::string
write_with_holes(const TemporaryFolder& folder, std::u8string_view name,
                 std::initializer_list<std::pair<std::uint64_t, std::string_view>> texts) {
    std::string place = folder.write(name, "");
#ifdef _WIN32
    // Without this, NTFS writes zeros into the hole.
    HANDLE handle = CreateFileW(native_path(place).c_str(), GENERIC_WRITE, 0, nullptr,
                                OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    CHECK(handle != INVALID_HANDLE_VALUE);
    DWORD ignored = 0;
    const bool is_sparse =
        DeviceIoControl(handle, FSCTL_SET_SPARSE, nullptr, 0, nullptr, 0, &ignored, nullptr) != 0;
    CloseHandle(handle);
    CHECK(is_sparse);
#endif
    std::fstream file(native_path(place), std::ios::in | std::ios::out | std::ios::binary);
    for (const auto& [position, text] : texts) {
        file.seekp(static_cast<std::streamoff>(position));
        file << text;
    }
    file.close();
    CHECK(file.good());
    return place;
}

// An open file of the desktop file functions, closed at the end.
class DesktopFile {
  public:
    explicit DesktopFile(const std::string& place)
        : functions_(desktop_functions()),
          result_(
              functions_.open(functions_.user_data, place.data(), place.size(), &file_, &size_)) {}
    ~DesktopFile() {
        if (result_ == RKPK_OK) {
            functions_.close(functions_.user_data, file_);
        }
    }
    DesktopFile(const DesktopFile&) = delete;
    DesktopFile& operator=(const DesktopFile&) = delete;
    DesktopFile(DesktopFile&&) = delete;
    DesktopFile& operator=(DesktopFile&&) = delete;

    [[nodiscard]] rkpk_result result() const { return result_; }
    [[nodiscard]] std::uint64_t size() const { return size_; }
    // The text of a read, or "<error N>" when it fails.
    [[nodiscard]] std::string read(std::uint64_t position, std::size_t size) const {
        std::string text(size, '?');
        std::size_t count = 0;
        const rkpk_result result = read_into(position, text.data(), size, count);
        if (result != RKPK_OK) {
            return "<error " + std::to_string(result) + ">";
        }
        text.resize(count);
        return text;
    }
    [[nodiscard]] rkpk_result read_into(std::uint64_t position, char* buffer, std::size_t size,
                                        std::size_t& count) const {
        return functions_.read(functions_.user_data, file_, position, buffer, size, &count);
    }

  private:
    rkpk_file_functions functions_;
    void* file_ = nullptr;
    std::uint64_t size_ = 0;
    // After the values that the open sets.
    rkpk_result result_;
};

constexpr std::size_t block_size = 4096;
constexpr std::size_t block_count = 64;

// A block with its own character in all its bytes, so that a read from a wrong
// position or a wrong file shows.
std::string numbered_block(char first, std::size_t index) {
    std::string block(block_size, static_cast<char>(first + static_cast<char>(index)));
    return block;
}

std::string numbered_blocks(char first) {
    std::string text;
    for (std::size_t index = 0; index < block_count; ++index) {
        text += numbered_block(first, index);
    }
    return text;
}

// Reads a file of numbered_blocks(first) from many threads at the same time, and
// gives the number of reads with wrong bytes.
std::size_t wrong_reads_of_many_threads(const DesktopFile& file, char first, std::size_t rounds,
                                        std::size_t thread_count = 8) {
    std::atomic<std::size_t> wrong_reads{0};
    std::vector<std::thread> threads;
    threads.reserve(thread_count);
    for (std::size_t thread = 0; thread < thread_count; ++thread) {
        threads.emplace_back([&file, &wrong_reads, first, rounds, thread] {
            for (std::size_t round = 0; round < rounds; ++round) {
                const std::size_t index = ((round * 7) + (thread * 13)) % block_count;
                if (file.read(index * block_size, block_size) != numbered_block(first, index)) {
                    ++wrong_reads;
                }
            }
        });
    }
    for (std::thread& thread : threads) {
        thread.join();
    }
    return wrong_reads;
}

// Puts another file at `path`, which has numbered_blocks('0'), as a build that
// saves a new pack does.
void replace_blocks(const TemporaryFolder& folder, const std::string& path) {
    const std::string next = folder.write(u8"next.bin", numbered_blocks('1'));
    std::error_code error;
    std::filesystem::rename(native_path(path), native_path(folder.path() + "/moved.bin"), error);
    CHECK(!error);
    std::filesystem::rename(native_path(next), native_path(path), error);
    CHECK(!error);
}

// A number that grows with each file that this program has open.
std::size_t open_file_level() {
#ifdef _WIN32
    DWORD count = 0;
    CHECK(GetProcessHandleCount(GetCurrentProcess(), &count) != 0);
    return count;
#else
    // The system gives the lowest number that is free.
    const int lowest = dup(STDERR_FILENO);
    CHECK(lowest >= 0);
    close(lowest);
    return static_cast<std::size_t>(lowest);
#endif
}

} // namespace

TEST_CASE("desktop files load from a folder") {
    const TemporaryFolder folder("files_load");
    create_folder(folder, u8"sound");
    std::string text = "line\r\n";
    text += '\0';
    text += "\x1A end";
    static_cast<void>(folder.write(u8"sound/step.txt", text));
    static_cast<void>(folder.write(u8"empty.txt", ""));
    const DesktopHost host(folder);

    CHECK(host.text("sound/step.txt") == text);
    CHECK(host.text("/sound/step.txt") == text);
    CHECK(host.result("empty.txt") == RKPK_OK);
    CHECK(host.text("empty.txt").empty());
}

TEST_CASE("desktop files load a name with letters outside ASCII") {
    const TemporaryFolder folder("files_utf8");
    create_folder(folder, u8"menü");
    static_cast<void>(folder.write(u8"menü/ñ 日本 😀.txt", "text"));
    const DesktopHost host(folder);

    CHECK(host.text("menü/ñ 日本 😀.txt") == "text");
}

TEST_CASE("desktop files give not found for a file or a folder that is not there") {
    const TemporaryFolder folder("files_missing");
    static_cast<void>(folder.write(u8"a.txt", "text"));
    const DesktopHost host(folder);

    CHECK(host.result("missing.txt") == RKPK_ERROR_NOT_FOUND);
    CHECK(host.result("missing/a.txt") == RKPK_ERROR_NOT_FOUND);
    // A file in the place of a folder.
    CHECK(host.result("a.txt/b.txt") == RKPK_ERROR_NOT_FOUND);
    // Longer than a name can be in the usual file systems.
    CHECK(host.result(std::string(1000, 'a')) == RKPK_ERROR_NOT_FOUND);
}

TEST_CASE("desktop files give not found for a folder at the path") {
    const TemporaryFolder folder("files_folder");
    create_folder(folder, u8"sound");
    const DesktopHost host(folder);

    CHECK(host.result("sound") == RKPK_ERROR_NOT_FOUND);
}

TEST_CASE("desktop files find a loose file next to a pack") {
    const TemporaryFolder folder("files_loose");
    create_folder(folder, u8"menü");
    const DesktopPackHost host(folder, "menü/a.txt");
    CHECK(host.text() == "pack");

    const std::string loose = folder.write(u8"menü/a.txt", "loose");
    CHECK(host.text() == "loose");
    std::error_code error;
    std::filesystem::remove(std::filesystem::path(std::u8string(loose.begin(), loose.end())),
                            error);
    CHECK(!error);
    CHECK(host.text() == "pack");
}

// A read error would stop the search and hide the file in the pack.
TEST_CASE("desktop files let a pack give a file that cannot be a loose file") {
    // A folder at the path, and a file in the place of a folder.
    const TemporaryFolder folder("files_not_loose");
    create_folder(folder, u8"sound");
    static_cast<void>(folder.write(u8"a.txt", "loose"));
    CHECK(DesktopPackHost(folder, "sound").text() == "pack");
    CHECK(DesktopPackHost(folder, "a.txt/b.txt").text() == "pack");
    // A part that is longer than a name can be, and a path that is too long
    // for macOS and Windows, but has only short parts.
    CHECK(DesktopPackHost(folder, std::string(300, 'n')).text() == "pack");
    std::string long_path = "p";
    while (long_path.size() < 1023) {
        long_path += "/p";
    }
    CHECK(DesktopPackHost(folder, long_path).text() == "pack");
    // Names that a file system can refuse: a character that Unicode does not
    // have, and the ones that Windows does not take.
    CHECK(DesktopPackHost(folder, "\xEF\xBF\xBF.txt").text() == "pack");
    CHECK(DesktopPackHost(folder, "what?<>|\"*.txt").text() == "pack");
}

#ifdef _WIN32
// A pack can come from a system that has such names, so a search for a loose
// file must go on.
TEST_CASE("desktop files give not found for a name that Windows cannot have") {
    const TemporaryFolder folder("files_name");
    const DesktopHost host(folder);

    CHECK(host.result("what?.txt") == RKPK_ERROR_NOT_FOUND);
    CHECK(host.result("a<b>.txt") == RKPK_ERROR_NOT_FOUND);
    CHECK(host.result("a|b\"*.txt") == RKPK_ERROR_NOT_FOUND);
}

TEST_CASE("desktop files give not found for a shared folder that is not there") {
    CHECK(DesktopFile(R"(\\localhost\rakit no such folder\a.txt)").result() ==
          RKPK_ERROR_NOT_FOUND);
}

TEST_CASE("desktop files load from a place with more than 259 characters") {
    const TemporaryFolder folder("files_long");
    // With the prefix, Windows has no short limit for the length.
    const std::string base = R"(\\?\)" + folder.path() + '\\' + std::string(200, 'a');
    const std::string place = base + '\\' + std::string(200, 'b');
    const auto native = [](const std::string& utf8) {
        return std::filesystem::path(std::u8string(utf8.begin(), utf8.end()));
    };
    REQUIRE(CreateDirectoryW(native(base).c_str(), nullptr) != 0);
    REQUIRE(CreateDirectoryW(native(place).c_str(), nullptr) != 0);
    REQUIRE(CreateDirectoryW(native(place + R"(\sound)").c_str(), nullptr) != 0);
    const std::string file = place + R"(\sound\step.txt)";
    HANDLE handle = CreateFileW(native(file).c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW,
                                FILE_ATTRIBUTE_NORMAL, nullptr);
    REQUIRE(handle != INVALID_HANDLE_VALUE);
    DWORD written = 0;
    CHECK(WriteFile(handle, "text", 4, &written, nullptr) != 0);
    CloseHandle(handle);

    TestHost host;
    host.functions = desktop_functions();
    REQUIRE(host.create() == RKPK_OK);
    CHECK(host.add_folder(place) != 0);
    CHECK(host.load("sound/step.txt").text == "text");
    CHECK(host.load("sound/missing.txt").result == RKPK_ERROR_NOT_FOUND);

    // The end of the test removes the folder, but not such long names.
    CHECK(DeleteFileW(native(file).c_str()) != 0);
    CHECK(RemoveDirectoryW(native(place + R"(\sound)").c_str()) != 0);
    CHECK(RemoveDirectoryW(native(place).c_str()) != 0);
    CHECK(RemoveDirectoryW(native(base).c_str()) != 0);
}

// These names are devices in each folder, so no loose file can have them.
TEST_CASE("desktop files give not found for a device name") {
    CHECK(DesktopFile("NUL").result() == RKPK_ERROR_NOT_FOUND);
    const TemporaryFolder folder("files_device");
    CHECK(DesktopPackHost(folder, "nul").text() == "pack");
    CHECK(DesktopPackHost(folder, "aux.txt").text() == "pack");
}

TEST_CASE("desktop files give a read error for a file that another program locks") {
    const TemporaryFolder folder("files_locked");
    const std::string path = folder.write(u8"locked.txt", "text");
    const std::filesystem::path native(std::u8string(path.begin(), path.end()));
    const DesktopHost host(folder);
    HANDLE lock = CreateFileW(native.c_str(), GENERIC_READ, 0, nullptr, OPEN_EXISTING,
                              FILE_ATTRIBUTE_NORMAL, nullptr);
    REQUIRE(lock != INVALID_HANDLE_VALUE);

    CHECK(host.result("locked.txt") == RKPK_ERROR_FILE_READ);
    CHECK(DesktopPackHost(folder, "locked.txt").result() == RKPK_ERROR_FILE_READ);
    CloseHandle(lock);
    CHECK(host.result("locked.txt") == RKPK_OK);
}
#else
TEST_CASE("desktop files give a read error for a file with no read permission") {
    if (geteuid() == 0) {
        std::printf("note: the root user can read each file, so there is no test\n");
        return;
    }
    const TemporaryFolder folder("files_permission");
    const std::string path = folder.write(u8"locked.txt", "text");
    REQUIRE(chmod(path.c_str(), 0) == 0);
    const DesktopHost host(folder);

    CHECK(host.result("locked.txt") == RKPK_ERROR_FILE_READ);
    // The file in a pack does not take its place.
    CHECK(DesktopPackHost(folder, "locked.txt").result() == RKPK_ERROR_FILE_READ);
}

TEST_CASE("desktop files give a read error for a file in a folder with no permission") {
    if (geteuid() == 0) {
        std::printf("note: the root user can read each folder, so there is no test\n");
        return;
    }
    const TemporaryFolder folder("files_closed_folder");
    create_folder(folder, u8"closed");
    static_cast<void>(folder.write(u8"closed/a.txt", "loose"));
    const std::string path = folder.path() + "/closed";
    REQUIRE(chmod(path.c_str(), 0) == 0);

    CHECK(DesktopPackHost(folder, "closed/a.txt").result() == RKPK_ERROR_FILE_READ);
    CHECK(chmod(path.c_str(), 0700) == 0);
}

TEST_CASE("desktop files give not found for a folder with no read permission") {
    const TemporaryFolder folder("files_folder_permission");
    create_folder(folder, u8"locked");
    const std::string path = folder.path() + "/locked";
    REQUIRE(chmod(path.c_str(), 0) == 0);
    const DesktopHost host(folder);

    CHECK(host.result("locked") == RKPK_ERROR_NOT_FOUND);
    CHECK(DesktopPackHost(folder, "locked").text() == "pack");
    // The end of the test removes the folder, and must look into it.
    CHECK(chmod(path.c_str(), 0700) == 0);
}

// With a normal open, the call would wait for a program that writes into the
// pipe.
TEST_CASE("desktop files give a read error for a pipe, and do not wait") {
    const TemporaryFolder folder("files_pipe");
    const std::string path = folder.path() + "/pipe";
    REQUIRE(mkfifo(path.c_str(), 0600) == 0);
    const DesktopHost host(folder);

    CHECK(host.result("pipe") == RKPK_ERROR_FILE_READ);
}

TEST_CASE("desktop files follow a link to a file") {
    const TemporaryFolder folder("files_link");
    const TemporaryFolder other("files_link_target");
    const std::string target = other.write(u8"a.txt", "text");
    REQUIRE(symlink(target.c_str(), (folder.path() + "/link.txt").c_str()) == 0);
    const DesktopHost host(folder);

    CHECK(host.text("link.txt") == "text");
}
#endif

TEST_CASE("desktop files leave no file open") {
    const TemporaryFolder folder("files_leak");
    create_folder(folder, u8"sound");
    static_cast<void>(folder.write(u8"a.txt", "text"));
    const DesktopHost host(folder);
#ifdef _WIN32
    const std::string device = "NUL";
    constexpr rkpk_result device_result = RKPK_ERROR_NOT_FOUND;
#else
    const std::string device = "/dev/null";
    constexpr rkpk_result device_result = RKPK_ERROR_FILE_READ;
#endif
    // Another part of the program can open a few files too, so there are many
    // rounds, and a small step is no error.
    constexpr std::size_t rounds = 100;
    const auto level_after = [](const auto& action) {
        const std::size_t before = open_file_level();
        for (std::size_t round = 0; round < rounds; ++round) {
            action();
        }
        const std::size_t after = open_file_level();
        return after > before ? after - before : 0;
    };

    CHECK(level_after([&] { CHECK(host.result("a.txt") == RKPK_OK); }) < rounds / 2);
    CHECK(level_after([&] { CHECK(host.result("sound") == RKPK_ERROR_NOT_FOUND); }) < rounds / 2);
    CHECK(level_after([&] { CHECK(DesktopFile(device).result() == device_result); }) < rounds / 2);
    const std::string blocks = folder.write(u8"blocks.bin", numbered_blocks('0'));
    CHECK(level_after([&] {
              CHECK(wrong_reads_of_many_threads(DesktopFile(blocks), '0', 20) == 0);
          }) < rounds / 2);
}

// On Windows, each open file has more handles when many threads read it. One
// thread needs only one.
TEST_CASE("desktop files open no more handles for the reads of one thread") {
    const TemporaryFolder folder("files_one_handle");
    const DesktopFile file(folder.write(u8"a.txt", "text"));
    REQUIRE(file.result() == RKPK_OK);
    const std::size_t before = open_file_level();
    for (int round = 0; round < 100; ++round) {
        CHECK(file.read(0, 4) == "text");
    }
    // Another part of the program can open a few files too.
    CHECK(open_file_level() < before + 10);
}

TEST_CASE("desktop files give a read error for a place with a zero byte") {
    const TemporaryFolder folder("files_zero_byte");
    std::string place = folder.write(u8"a", "text");
    place += '\0';
    place += 'b';
    const DesktopFile file(place);

    CHECK(file.result() == RKPK_ERROR_FILE_READ);
}

TEST_CASE("desktop files read at a position, up to the end of the file") {
    const TemporaryFolder folder("files_position");
    const DesktopFile file(folder.write(u8"digits.txt", "0123456789"));
    REQUIRE(file.result() == RKPK_OK);

    CHECK(file.size() == 10);
    CHECK(file.read(0, 10) == "0123456789");
    CHECK(file.read(7, 2) == "78");
    // The order of the reads does not matter.
    CHECK(file.read(2, 3) == "234");
    CHECK(file.read(0, 0).empty());
    CHECK(file.read(8, 100) == "89");
    CHECK(file.read(10, 5).empty());
    CHECK(file.read(1000, 5).empty());
    // Positions that would start again at a small one with 32 bits, and that
    // do not fit in the signed positions of the operating systems.
    CHECK(file.read((std::uint64_t{1} << 32U) + 3, 5).empty());
    CHECK(file.read((std::uint64_t{1} << 63U) - 2, 5).empty());
    CHECK(file.read((std::uint64_t{1} << 63U) + 3, 5).empty());
    CHECK(file.read(std::numeric_limits<std::uint64_t>::max(), 5).empty());
}

TEST_CASE("desktop files read one open file from many threads at the same time") {
    const TemporaryFolder folder("files_threads");
    const DesktopFile file(folder.write(u8"blocks.bin", numbered_blocks('0')));
    REQUIRE(file.result() == RKPK_OK);

    CHECK(wrong_reads_of_many_threads(file, '0', 200) == 0);
    // More threads than an open file has handles on Windows.
    CHECK(wrong_reads_of_many_threads(file, '0', 200, 40) == 0);
}

TEST_CASE("desktop files read an empty file") {
    const TemporaryFolder folder("files_empty");
    const DesktopFile file(folder.write(u8"empty.bin", ""));
    REQUIRE(file.result() == RKPK_OK);

    CHECK(file.size() == 0);
    CHECK(file.read(0, 5).empty());
    CHECK(file.read(5, 5).empty());
}

TEST_CASE("desktop files read positions above 4 GiB") {
    constexpr std::uint64_t limit = std::uint64_t{1} << 32U;
    const TemporaryFolder folder("files_large");
    const DesktopFile file(write_with_holes(
        folder, u8"large.bin", {{0, "near"}, {limit - 3, "border"}, {limit + 100, "far"}}));
    REQUIRE(file.result() == RKPK_OK);

    CHECK(file.size() == limit + 103);
    CHECK(file.read(0, 4) == "near");
    CHECK(file.read(limit - 3, 6) == "border");
    CHECK(file.read(limit + 100, 10) == "far");
    CHECK(file.read(limit + 103, 10).empty());
}

// The buffer of the large read tells its state, so the test needs no clock: the
// small read starts after the first byte came, and the last byte is not there
// yet when it ends. When the small read has to wait, no round can show this.
TEST_CASE("desktop files do a small read during a large read of the same open file") {
    constexpr std::size_t large_size = std::size_t{256} << 20U;
    constexpr int rounds = 20;
    const TemporaryFolder folder("files_small_read");
    const DesktopFile file(
        write_with_holes(folder, u8"large.bin", {{0, "first"}, {large_size - 4, "last"}}));
    REQUIRE(file.result() == RKPK_OK);

    std::string buffer(large_size, '?');
    // The system writes into the buffer while this thread looks at it.
    const volatile char* first = buffer.data();
    const volatile char* last = &buffer.back();
    [[maybe_unused]] const std::size_t level = open_file_level();
    bool is_during = false;
    for (int round = 0; round < rounds && !is_during; ++round) {
        buffer.front() = '?';
        buffer.back() = '?';
        std::atomic<bool> is_done{false};
        bool is_right = false;
        std::thread large([&] {
            std::size_t count = 0;
            is_right = file.read_into(0, buffer.data(), large_size, count) == RKPK_OK &&
                       count == large_size;
            is_done = true;
        });
        while (*first == '?' && !is_done) {
            std::this_thread::yield();
        }
        const std::string small = file.read(0, 5);
        is_during = *last == '?';
        large.join();
#ifdef _WIN32
        // The small read had a handle of its own: with a shared one, it can be
        // lucky between two parts of the large read.
        is_during = is_during && open_file_level() > level;
#endif
        CHECK(is_right);
        CHECK(small == "first");
        CHECK(buffer.ends_with("last"));
    }
    CHECK(is_during);
}

// The size of an open file is the one at its open, so a read can start after the
// new end.
TEST_CASE("desktop files read a file that another program made smaller") {
    const TemporaryFolder folder("files_smaller");
    const std::string path = folder.write(u8"digits.txt", "0123456789");
    const DesktopFile file(path);
    REQUIRE(file.result() == RKPK_OK);
    std::error_code error;
    std::filesystem::resize_file(native_path(path), 4, error);
    REQUIRE(!error);

    CHECK(file.read(0, 10) == "0123");
    CHECK(file.read(2, 5) == "23");
    CHECK(file.read(4, 5).empty());
    CHECK(file.read(8, 2).empty());
}

TEST_CASE("desktop files let another program replace a file while it is open") {
    const TemporaryFolder folder("files_replace");
    const std::string path = folder.write(u8"a.txt", "old");
    const std::string next = folder.write(u8"next.txt", "new");
    const auto native = [](const std::string& utf8) {
        return std::filesystem::path(std::u8string(utf8.begin(), utf8.end()));
    };
    const DesktopFile file(path);
    REQUIRE(file.result() == RKPK_OK);
    std::error_code error;
    std::filesystem::rename(native(path), native(folder.path() + "/moved.txt"), error);
    CHECK(!error);
    std::filesystem::rename(native(next), native(path), error);
    CHECK(!error);

    CHECK(file.read(0, 10) == "old");
    CHECK(DesktopFile(path).read(0, 10) == "new");
}

// All threads read the file that was at the place at the open.
TEST_CASE("desktop files read from many threads after another program replaced the file") {
    const TemporaryFolder folder("files_replace_threads");
    const std::string path = folder.write(u8"blocks.bin", numbered_blocks('0'));
    const DesktopFile file(path);
    REQUIRE(file.result() == RKPK_OK);
    replace_blocks(folder, path);

    CHECK(wrong_reads_of_many_threads(file, '0', 200) == 0);
}

#ifdef _WIN32
// Through a network, Windows finds an open file by its path again when it makes
// another handle for it, and that can be the new file.
TEST_CASE("desktop files read from many threads after a replace on a network drive") {
    const TemporaryFolder folder("files_replace_network");
    const std::string path = folder.write(u8"blocks.bin", numbered_blocks('0'));
    // The share that Windows has for each drive, for example \\localhost\C$.
    const DesktopFile file(R"(\\localhost\)" + path.substr(0, 1) + '$' + path.substr(2));
    if (file.result() != RKPK_OK) {
        std::printf("note: this user cannot open the share of the drive, so there is no test\n");
        return;
    }
    replace_blocks(folder, path);

    const std::size_t before = open_file_level();
    CHECK(wrong_reads_of_many_threads(file, '0', 200) == 0);
    // No handle for the new file stays open.
    CHECK(open_file_level() < before + 50);
}

TEST_CASE("desktop files give a read error for a locked part, and read it later") {
    const TemporaryFolder folder("files_locked_part");
    const std::string path = folder.write(u8"digits.txt", "0123456789");
    const DesktopFile file(path);
    REQUIRE(file.result() == RKPK_OK);
    HANDLE other = CreateFileW(native_path(path).c_str(), GENERIC_READ | GENERIC_WRITE,
                               FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING,
                               FILE_ATTRIBUTE_NORMAL, nullptr);
    REQUIRE(other != INVALID_HANDLE_VALUE);
    CHECK(LockFile(other, 4, 0, 2, 0) != 0);

    // More times than an open file has handles.
    for (int round = 0; round < 40; ++round) {
        CHECK(file.read(0, 10) == "<error 7>");
    }
    CHECK(file.read(0, 4) == "0123");
    CloseHandle(other);
    CHECK(file.read(0, 10) == "0123456789");
}
#endif

TEST_CASE("desktop files read from many threads after another program deleted the file") {
    const TemporaryFolder folder("files_delete_threads");
    const std::string path = folder.write(u8"blocks.bin", numbered_blocks('0'));
    const DesktopFile file(path);
    REQUIRE(file.result() == RKPK_OK);
    std::error_code error;
    CHECK(std::filesystem::remove(native_path(path), error));
    CHECK(!error);
    CHECK(wrong_reads_of_many_threads(file, '0', 200) == 0);
}

TEST_CASE("desktop files get functions rejects null and a wrong struct size") {
    CHECK(rkpk_desktop_files_get_functions(nullptr) == RKPK_ERROR_INVALID_ARGUMENT);
    for (const std::size_t size :
         {std::size_t{0}, sizeof(rkpk_file_functions) - 1, sizeof(rkpk_file_functions) + 1}) {
        // Room for a struct of a newer version.
        std::array<rkpk_file_functions, 2> functions{};
        int marker = 0;
        functions[0].struct_size = static_cast<std::uint32_t>(size);
        functions[0].user_data = &marker;
        const rkpk_file_functions filled = desktop_functions();
        functions[0].open = filled.open;
        functions[0].read = filled.read;
        CHECK(rkpk_desktop_files_get_functions(functions.data()) == RKPK_ERROR_INVALID_STRUCT_SIZE);
        CHECK(functions[0].struct_size == size);
        // A size of 0 covers no field, so the function writes none.
        CHECK(functions[0].user_data == (size == 0 ? &marker : nullptr));
        CHECK(functions[0].open == (size == 0 ? filled.open : nullptr));
        CHECK(functions[0].read == (size == 0 ? filled.read : nullptr));
    }
}
