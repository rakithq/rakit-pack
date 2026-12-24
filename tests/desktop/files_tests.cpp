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
#include <limits>
#include <string>
#include <string_view>
#include <system_error>
#include <thread>
#include <vector>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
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
        const rkpk_result result =
            functions_.read(functions_.user_data, file_, position, text.data(), size, &count);
        if (result != RKPK_OK) {
            return "<error " + std::to_string(result) + ">";
        }
        text.resize(count);
        return text;
    }

  private:
    rkpk_file_functions functions_;
    void* file_ = nullptr;
    std::uint64_t size_ = 0;
    // After the values that the open sets.
    rkpk_result result_;
};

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

// Each block of the file has its own number in all its bytes, so a read from
// a wrong position shows.
TEST_CASE("desktop files read one open file from many threads at the same time") {
    constexpr std::size_t block_size = 4096;
    constexpr std::size_t block_count = 64;
    constexpr std::size_t thread_count = 8;
    constexpr std::size_t rounds = 200;
    const auto block = [](std::size_t index) {
        return std::string(block_size, static_cast<char>('0' + index));
    };
    std::string text;
    for (std::size_t index = 0; index < block_count; ++index) {
        text += block(index);
    }
    const TemporaryFolder folder("files_threads");
    const DesktopFile file(folder.write(u8"blocks.bin", text));
    REQUIRE(file.result() == RKPK_OK);

    std::atomic<std::size_t> wrong_reads{0};
    std::vector<std::thread> threads;
    threads.reserve(thread_count);
    for (std::size_t thread = 0; thread < thread_count; ++thread) {
        threads.emplace_back([&file, &wrong_reads, &block, thread] {
            for (std::size_t round = 0; round < rounds; ++round) {
                const std::size_t index = ((round * 7) + (thread * 13)) % block_count;
                if (file.read(index * block_size, block_size) != block(index)) {
                    ++wrong_reads;
                }
            }
        });
    }
    for (std::thread& thread : threads) {
        thread.join();
    }
    CHECK(wrong_reads == 0);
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
