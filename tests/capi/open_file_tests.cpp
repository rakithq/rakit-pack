// Tests of open files: rkpk_file_open, rkpk_file_get_size, rkpk_file_read and
// rkpk_file_close, from one thread. thread_tests.cpp has the ones with many
// threads.
#include "global_new_counter.hpp"
#include "made_pack.hpp"
#include "rakit_pack.h"
#include "rakit_test.hpp"
#include "test_host.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

using rakit::test::Loaded;
using rakit::test::make_pack;
using rakit::test::TestHost;

namespace {

constexpr std::uint64_t last_position = std::numeric_limits<std::uint64_t>::max();

// The size of an open file, or a number that no test file has.
std::uint64_t size_of(const TestHost& host, rkpk_file file) {
    std::uint64_t size = 0;
    return rkpk_file_get_size(host.context, file, &size) == RKPK_OK ? size : last_position;
}

// Opens `path`, which must fail and give the handle 0.
rkpk_result open_fails_with(const TestHost& host, std::string_view path) {
    rkpk_file file = 7;
    const rkpk_result result = rkpk_file_open(host.context, path.data(), path.size(), &file);
    CHECK(file == 0);
    return result;
}

// True when all functions say that `file` names nothing, and set their outputs
// to 0.
bool is_invalid(const TestHost& host, rkpk_file file) {
    std::uint64_t size = 7;
    char byte = 0;
    std::size_t count = 7;
    return rkpk_file_get_size(host.context, file, &size) == RKPK_ERROR_INVALID_HANDLE &&
           size == 0 &&
           rkpk_file_read(host.context, file, 0, &byte, 1, &count) == RKPK_ERROR_INVALID_HANDLE &&
           count == 0 && rkpk_file_close(host.context, file) == RKPK_ERROR_INVALID_HANDLE;
}

// Opens "a.txt" until the context gives no more files, and gives the handles.
std::vector<rkpk_file> open_until_full(const TestHost& host) {
    std::vector<rkpk_file> files;
    // The limit stops a library that never says that the table is full.
    while (files.size() < 1000) {
        const rkpk_file file = host.open("a.txt");
        if (file == 0) {
            break;
        }
        files.push_back(file);
    }
    return files;
}

void close_all(const TestHost& host, std::span<const rkpk_file> files) {
    for (const rkpk_file file : files) {
        CHECK(rkpk_file_close(host.context, file) == RKPK_OK);
    }
}

} // namespace

TEST_CASE("open file gives its size and its parts from a folder") {
    TestHost host;
    host.files.add("data/a.txt", "0123456789");
    REQUIRE(host.create() == RKPK_OK);
    host.add_folder("data");

    const rkpk_file file = host.open("a.txt");
    REQUIRE(file != 0);
    CHECK(size_of(host, file) == 10);
    CHECK(host.read(file, 0, 4).text == "0123");
    CHECK(host.read(file, 7, 2).text == "78");
    // The order of the reads does not matter.
    CHECK(host.read(file, 2, 3).text == "234");
    CHECK(rkpk_file_close(host.context, file) == RKPK_OK);
}

TEST_CASE("open file gives its size and its parts from a pack") {
    TestHost host;
    // The library must add the position of the file in the pack to each read.
    host.files.add("game/base.rkpk", make_pack({{"a.txt", "first"}, {"b.txt", "0123456789"}}));
    REQUIRE(host.create() == RKPK_OK);
    host.add_pack("game/base.rkpk");

    const rkpk_file file = host.open("/b.txt");
    REQUIRE(file != 0);
    CHECK(size_of(host, file) == 10);
    CHECK(host.read(file, 0, 10).text == "0123456789");
    CHECK(host.read(file, 7, 2).text == "78");
    CHECK(rkpk_file_close(host.context, file) == RKPK_OK);
}

// The files start at 64 and 128 in the pack, with zero bytes between them, so
// a read that goes too far would give these bytes or the next file.
TEST_CASE("open file never gives bytes after its end") {
    TestHost host;
    const std::string full(64, 'f');
    host.files.add("base.rkpk", make_pack({{"a.txt", "abc"}, {"b.bin", full}, {"c.txt", "next"}}));
    host.files.add("data/loose.txt", "abc");
    REQUIRE(host.create() == RKPK_OK);
    host.add_pack("base.rkpk", RKPK_SOURCE_NO_LOOSE_FILES);
    host.add_folder("data");

    for (const std::string_view path : {"a.txt", "loose.txt"}) {
        const rkpk_file file = host.open(path);
        CHECK(host.read(file, 0, 200).text == "abc");
        CHECK(host.read(file, 2, 200).text == "c");
        CHECK(host.read(file, 2, 1).text == "c");
        for (const std::uint64_t position : {
                 std::uint64_t{3},
                 std::uint64_t{4},
                 std::uint64_t{64},
                 std::uint64_t{1} << 32U,
                 std::uint64_t{1} << 63U,
                 last_position - 64,
                 last_position,
             }) {
            const Loaded part = host.read(file, position, 200);
            CHECK(part.result == RKPK_OK);
            CHECK(part.text.empty());
        }
        CHECK(rkpk_file_close(host.context, file) == RKPK_OK);
    }
    // There is no zero byte between this file and the next one.
    const rkpk_file file = host.open("b.bin");
    CHECK(host.read(file, 0, 65).text == full);
    CHECK(host.read(file, 63, 2).text == "f");
    CHECK(host.read(file, 64, 1).text.empty());
    CHECK(rkpk_file_close(host.context, file) == RKPK_OK);
}

TEST_CASE("open file reads no bytes for the size 0, also with no buffer") {
    TestHost host;
    host.files.add("data/a.txt", "text");
    REQUIRE(host.create() == RKPK_OK);
    host.add_folder("data");
    const rkpk_file file = host.open("a.txt");

    std::size_t count = 7;
    CHECK(rkpk_file_read(host.context, file, 1, nullptr, 0, &count) == RKPK_OK);
    CHECK(count == 0);
    CHECK(rkpk_file_close(host.context, file) == RKPK_OK);
}

TEST_CASE("open file with no bytes has the size 0 and gives none") {
    TestHost host;
    host.files.add("base.rkpk", make_pack({{"empty.txt", ""}, {"next.txt", "next"}}));
    host.files.add("data/loose.txt", "");
    REQUIRE(host.create() == RKPK_OK);
    host.add_pack("base.rkpk", RKPK_SOURCE_NO_LOOSE_FILES);
    host.add_folder("data");

    for (const std::string_view path : {"empty.txt", "loose.txt"}) {
        const rkpk_file file = host.open(path);
        REQUIRE(file != 0);
        CHECK(size_of(host, file) == 0);
        const Loaded part = host.read(file, 0, 10);
        CHECK(part.result == RKPK_OK);
        CHECK(part.text.empty());
        CHECK(rkpk_file_close(host.context, file) == RKPK_OK);
    }
}

TEST_CASE("open gives the errors of the search and the handle 0") {
    TestHost host;
    host.files.add("game/base.rkpk", make_pack({{"locked.txt", "pack"}}));
    host.files.fail_open("game/locked.txt", RKPK_ERROR_FILE_READ);
    host.files.fail_open("game/memory.txt", RKPK_ERROR_OUT_OF_MEMORY);
    REQUIRE(host.create() == RKPK_OK);
    host.add_pack("game/base.rkpk");

    CHECK(open_fails_with(host, "missing.txt") == RKPK_ERROR_NOT_FOUND);
    CHECK(open_fails_with(host, "../a.txt") == RKPK_ERROR_INVALID_PATH);
    CHECK(open_fails_with(host, "") == RKPK_ERROR_INVALID_PATH);
    CHECK(open_fails_with(host, std::string_view()) == RKPK_ERROR_INVALID_PATH);
    // The file in the pack does not take the place of a file with a problem.
    CHECK(open_fails_with(host, "locked.txt") == RKPK_ERROR_FILE_READ);
    CHECK(open_fails_with(host, "memory.txt") == RKPK_ERROR_OUT_OF_MEMORY);
    CHECK(host.files.open_files() == 1);
}

TEST_CASE("open finds the same file as a load") {
    TestHost host;
    host.files.add("game/base.rkpk",
                   make_pack({{"a.txt", "base a"}, {"b.txt", "base b"}, {"c.txt", "base c"}}));
    host.files.add("game/patch.rkpk", make_pack({{"b.txt", "patch b"}}));
    host.files.add("game/c.txt", "loose c");
    host.files.add("mod/a.txt", "player a");
    REQUIRE(host.create() == RKPK_OK);
    host.add_pack("game/base.rkpk");
    host.add_pack("game/patch.rkpk");
    host.add_folder("mod", "player");

    for (const auto& [path, text] : {
             std::pair<std::string_view, std::string_view>{"a.txt", "base a"},
             {"b.txt", "patch b"},
             {"c.txt", "loose c"},
             {"player/a.txt", "player a"},
         }) {
        const rkpk_file file = host.open(path);
        CHECK(host.read(file, 0, 100).text == text);
        CHECK(host.load(path).text == text);
        CHECK(rkpk_file_close(host.context, file) == RKPK_OK);
    }
}

// Music must not change in the middle.
TEST_CASE("open file stays on its source when a new loose file or source comes") {
    TestHost host;
    host.files.add("game/base.rkpk", make_pack({{"a.txt", "old pack"}}));
    REQUIRE(host.create() == RKPK_OK);
    host.add_pack("game/base.rkpk");
    const rkpk_file from_pack = host.open("a.txt");
    CHECK(host.read(from_pack, 0, 3).text == "old");

    host.files.add("game/a.txt", "a new loose file");
    CHECK(host.read(from_pack, 4, 100).text == "pack");
    CHECK(size_of(host, from_pack) == 8);
    const rkpk_file loose = host.open("a.txt");
    CHECK(host.read(loose, 0, 100).text == "a new loose file");

    // So many sources that the source list must take new memory.
    host.files.add("last/a.txt", "last");
    for (int count = 0; count < 40; ++count) {
        CHECK(host.add_folder("last") != 0);
    }
    CHECK(host.read(from_pack, 0, 100).text == "old pack");
    CHECK(host.read(loose, 0, 100).text == "a new loose file");
    const rkpk_file last = host.open("a.txt");
    CHECK(host.read(last, 0, 100).text == "last");
    for (const rkpk_file file : {from_pack, loose, last}) {
        CHECK(rkpk_file_close(host.context, file) == RKPK_OK);
    }
}

TEST_CASE("open file keeps its size when a loose file becomes smaller") {
    TestHost host;
    host.files.add("data/a.txt", "0123456789");
    REQUIRE(host.create() == RKPK_OK);
    host.add_folder("data");
    const rkpk_file file = host.open("a.txt");

    host.files.cut("data/a.txt", 4);
    CHECK(size_of(host, file) == 10);
    CHECK(host.read(file, 2, 5).text == "23");
    const Loaded after = host.read(file, 6, 2);
    CHECK(after.result == RKPK_OK);
    CHECK(after.text.empty());
    CHECK(rkpk_file_close(host.context, file) == RKPK_OK);
}

TEST_CASE("open file gives no bytes that a loose file got after the open") {
    TestHost host;
    host.files.add("data/a.txt", "0123");
    REQUIRE(host.create() == RKPK_OK);
    host.add_folder("data");
    const rkpk_file file = host.open("a.txt");

    host.files.grow("data/a.txt", "4567");
    CHECK(size_of(host, file) == 4);
    CHECK(host.read(file, 2, 5).text == "23");
    CHECK(host.read(file, 4, 5).text.empty());
    CHECK(rkpk_file_close(host.context, file) == RKPK_OK);
}

// The file list promises the bytes, so the pack is damaged.
TEST_CASE("open file gives a read error when its pack became smaller") {
    TestHost host;
    host.files.add("base.rkpk", make_pack({{"a.txt", "0123456789"}}));
    REQUIRE(host.create() == RKPK_OK);
    host.add_pack("base.rkpk", RKPK_SOURCE_NO_LOOSE_FILES);
    const rkpk_file file = host.open("a.txt");

    host.files.cut("base.rkpk", 64 + 4);
    CHECK(host.read(file, 0, 4).text == "0123");
    CHECK(host.read(file, 2, 5).result == RKPK_ERROR_FILE_READ);
    CHECK(host.read(file, 2, 5).text.empty());
    CHECK(host.read(file, 6, 2).result == RKPK_ERROR_FILE_READ);
    CHECK(rkpk_file_close(host.context, file) == RKPK_OK);
}

TEST_CASE("open file gives the error of a failed read and stays open") {
    TestHost host;
    host.files.add("data/a.txt", "text");
    REQUIRE(host.create() == RKPK_OK);
    host.add_folder("data");
    const rkpk_file file = host.open("a.txt");

    host.files.fail_read("data/a.txt", RKPK_ERROR_FILE_READ);
    CHECK(host.read(file, 0, 4).result == RKPK_ERROR_FILE_READ);
    CHECK(host.read(file, 0, 4).text.empty());
    host.files.fail_read("data/a.txt", RKPK_ERROR_OUT_OF_MEMORY);
    CHECK(host.read(file, 0, 4).result == RKPK_ERROR_OUT_OF_MEMORY);
    // The file is open, so it is not missing, and the handle is right.
    host.files.fail_read("data/a.txt", RKPK_ERROR_NOT_FOUND);
    CHECK(host.read(file, 0, 4).result == RKPK_ERROR_FILE_READ);
    host.files.fail_read("data/a.txt", RKPK_ERROR_INVALID_HANDLE);
    CHECK(host.read(file, 0, 4).result == RKPK_ERROR_FILE_READ);
    host.files.fail_read("data/a.txt", RKPK_OK);
    CHECK(host.read(file, 0, 4).text == "text");
    CHECK(rkpk_file_close(host.context, file) == RKPK_OK);
}

// Such a count would make the game read memory after its buffer.
TEST_CASE("open file gives a read error when the host counts too many bytes") {
    TestHost host;
    host.files.add("data/a.txt", "text");
    host.functions.read = [](void* /*user_data*/, void* /*file*/, std::uint64_t /*position*/,
                             void* /*buffer*/, std::size_t size, std::size_t* out_size) {
        *out_size = size + 1;
        return rkpk_result{RKPK_OK};
    };
    REQUIRE(host.create() == RKPK_OK);
    host.add_folder("data");
    const rkpk_file file = host.open("a.txt");

    CHECK(host.read(file, 0, 2).result == RKPK_ERROR_FILE_READ);
    CHECK(host.read(file, 0, 2).text.empty());
    CHECK(rkpk_file_close(host.context, file) == RKPK_OK);
}

TEST_CASE("open file makes no checksum test") {
    TestHost host;
    std::string pack = make_pack({{"a.txt", "text"}});
    pack.at(64) = 'T';
    host.files.add("base.rkpk", pack);
    REQUIRE(host.create() == RKPK_OK);
    host.add_pack("base.rkpk");

    CHECK(host.load("a.txt").result == RKPK_ERROR_CHECKSUM);
    const rkpk_file file = host.open("a.txt");
    CHECK(host.read(file, 0, 4).text == "Text");
    CHECK(rkpk_file_close(host.context, file) == RKPK_OK);
}

TEST_CASE("open file needs no allocation and no operator new") {
    TestHost host;
    host.files.add("base.rkpk", make_pack({{"a.txt", "pack"}}));
    host.files.add("loose.txt", "loose");
    REQUIRE(host.create() == RKPK_OK);
    host.add_pack("base.rkpk");
    const std::size_t memory = host.allocator.total_allocations();
    const std::size_t new_calls = rakit::test::global_new_calls();

    std::array<char, 8> buffer{};
    for (const std::string_view path : {"a.txt", "loose.txt"}) {
        const rkpk_file file = host.open(path);
        std::uint64_t size = 0;
        std::size_t count = 0;
        CHECK(rkpk_file_get_size(host.context, file, &size) == RKPK_OK);
        CHECK(rkpk_file_read(host.context, file, 0, buffer.data(), buffer.size(), &count) ==
              RKPK_OK);
        CHECK(count == size);
        CHECK(rkpk_file_close(host.context, file) == RKPK_OK);
    }
    CHECK(host.allocator.total_allocations() == memory);
    CHECK(rakit::test::global_new_calls() == new_calls);
}

TEST_CASE("open file functions reject null arguments") {
    TestHost host;
    host.files.add("data/a.txt", "text");
    REQUIRE(host.create() == RKPK_OK);
    host.add_folder("data");
    rkpk_file none = 7;
    CHECK(rkpk_file_open(nullptr, "a.txt", 5, &none) == RKPK_ERROR_INVALID_ARGUMENT);
    CHECK(none == 0);
    none = 7;
    CHECK(rkpk_file_open(host.context, nullptr, 5, &none) == RKPK_ERROR_INVALID_ARGUMENT);
    CHECK(none == 0);
    CHECK(rkpk_file_open(host.context, "a.txt", 5, nullptr) == RKPK_ERROR_INVALID_ARGUMENT);
    // The last call opened nothing.
    CHECK(host.files.open_files() == 0);

    const rkpk_file file = host.open("a.txt");
    std::uint64_t size = 7;
    CHECK(rkpk_file_get_size(nullptr, file, &size) == RKPK_ERROR_INVALID_ARGUMENT);
    CHECK(size == 0);
    CHECK(rkpk_file_get_size(host.context, file, nullptr) == RKPK_ERROR_INVALID_ARGUMENT);
    char byte = 0;
    std::size_t count = 7;
    CHECK(rkpk_file_read(nullptr, file, 0, &byte, 1, &count) == RKPK_ERROR_INVALID_ARGUMENT);
    CHECK(count == 0);
    count = 7;
    CHECK(rkpk_file_read(host.context, file, 0, nullptr, 1, &count) == RKPK_ERROR_INVALID_ARGUMENT);
    CHECK(count == 0);
    CHECK(rkpk_file_read(host.context, file, 0, &byte, 1, nullptr) == RKPK_ERROR_INVALID_ARGUMENT);
    CHECK(rkpk_file_close(nullptr, file) == RKPK_ERROR_INVALID_ARGUMENT);
    CHECK(rkpk_file_close(host.context, file) == RKPK_OK);
}

TEST_CASE("file close closes a loose file and not the pack of a packed one") {
    TestHost host;
    host.files.add("base.rkpk", make_pack({{"a.txt", "pack"}}));
    host.files.add("loose.txt", "loose");
    REQUIRE(host.create() == RKPK_OK);
    host.add_pack("base.rkpk");
    REQUIRE(host.files.open_files() == 1);

    const rkpk_file loose = host.open("loose.txt");
    CHECK(host.files.open_files() == 2);
    const rkpk_file packed = host.open("a.txt");
    CHECK(host.files.open_files() == 2);
    CHECK(rkpk_file_close(host.context, loose) == RKPK_OK);
    CHECK(host.files.open_files() == 1);
    CHECK(rkpk_file_close(host.context, packed) == RKPK_OK);
    CHECK(host.files.open_files() == 1);
    CHECK(host.load("a.txt").text == "pack");
}

TEST_CASE("open file has a handle of its own at each open") {
    TestHost host;
    host.files.add("data/a.txt", "a");
    host.files.add("data/b.txt", "b");
    REQUIRE(host.create() == RKPK_OK);
    host.add_folder("data");
    const rkpk_file first = host.open("a.txt");
    const rkpk_file second = host.open("a.txt");
    const rkpk_file other = host.open("b.txt");
    CHECK(first != second);
    CHECK(rkpk_file_close(host.context, first) == RKPK_OK);
    CHECK(host.read(second, 0, 1).text == "a");
    CHECK(host.read(other, 0, 1).text == "b");
    CHECK(is_invalid(host, first));
    CHECK(rkpk_file_close(host.context, second) == RKPK_OK);
    CHECK(rkpk_file_close(host.context, other) == RKPK_OK);
}

TEST_CASE("open gives an error when too many files are open, and works after a close") {
    TestHost host;
    host.files.add("data/a.txt", "text");
    host.files.add("data/b.txt", "other");
    host.files.fail_open("data/locked.txt", RKPK_ERROR_FILE_READ);
    host.desc.max_open_files = 3;
    REQUIRE(host.create() == RKPK_OK);
    host.add_folder("data");
    std::vector<rkpk_file> files = open_until_full(host);
    REQUIRE(files.size() == 3);

    CHECK(open_fails_with(host, "a.txt") == RKPK_ERROR_TOO_MANY_OPEN_FILES);
    // The file that did not get a slot is closed again.
    CHECK(host.files.open_files() == 3);
    // A load needs no slot in the table.
    CHECK(host.load("a.txt").text == "text");
    // The other errors are the same as with a free slot.
    CHECK(open_fails_with(host, "missing.txt") == RKPK_ERROR_NOT_FOUND);
    CHECK(open_fails_with(host, "locked.txt") == RKPK_ERROR_FILE_READ);
    CHECK(open_fails_with(host, "../a.txt") == RKPK_ERROR_INVALID_PATH);

    CHECK(rkpk_file_close(host.context, files[1]) == RKPK_OK);
    files[1] = host.open("b.txt");
    CHECK(files[1] != 0);
    CHECK(open_fails_with(host, "a.txt") == RKPK_ERROR_TOO_MANY_OPEN_FILES);
    CHECK(host.read(files[0], 0, 10).text == "text");
    CHECK(host.read(files[1], 0, 10).text == "other");
    CHECK(host.read(files[2], 0, 10).text == "text");
    close_all(host, files);
    CHECK(host.files.open_files() == 0);
}

TEST_CASE("open that fails takes no slot in the table") {
    TestHost host;
    host.files.add("data/a.txt", "text");
    host.files.fail_open("data/locked.txt", RKPK_ERROR_FILE_READ);
    host.desc.max_open_files = 2;
    REQUIRE(host.create() == RKPK_OK);
    host.add_folder("data");
    for (int count = 0; count < 5; ++count) {
        CHECK(open_fails_with(host, "missing.txt") == RKPK_ERROR_NOT_FOUND);
        CHECK(open_fails_with(host, "locked.txt") == RKPK_ERROR_FILE_READ);
        const std::vector<rkpk_file> files = open_until_full(host);
        CHECK(files.size() == 2);
        close_all(host, files);
    }
}

TEST_CASE("open takes 64 files when the description has no maximum") {
    TestHost host;
    host.files.add("data/a.txt", "text");
    REQUIRE(host.create() == RKPK_OK);
    host.add_folder("data");

    const std::vector<rkpk_file> files = open_until_full(host);
    CHECK(files.size() == 64);
    close_all(host, files);
}

// Sizes around a power of two, because a handle has the number of the slot in
// its low bits.
TEST_CASE("open file has the right bytes in a table of each size") {
    for (const std::uint32_t maximum : {1U, 2U, 3U, 4U, 5U, 63U, 65U, 255U, 256U, 257U}) {
        TestHost host;
        host.desc.max_open_files = maximum;
        REQUIRE(host.create() == RKPK_OK);
        host.add_folder("data");
        std::vector<rkpk_file> files;
        for (std::uint32_t index = 0; index < maximum; ++index) {
            const std::string path = std::to_string(index);
            host.files.add("data/" + path, "file " + path);
            files.push_back(host.open(path));
        }
        for (std::uint32_t index = 0; index < maximum; ++index) {
            CHECK(host.read(files[index], 0, 100).text == "file " + std::to_string(index));
        }
        CHECK(open_fails_with(host, "0") == RKPK_ERROR_TOO_MANY_OPEN_FILES);
        close_all(host, files);
    }
}

TEST_CASE("open file rejects 0, a random handle and a changed one") {
    TestHost host;
    host.files.add("data/a.txt", "text");
    host.desc.max_open_files = 5;
    REQUIRE(host.create() == RKPK_OK);
    const rkpk_source source = host.add_folder("data");
    // No file was open yet.
    for (rkpk_file handle = 0; handle < 100; ++handle) {
        CHECK(is_invalid(host, handle));
    }
    const rkpk_file file = host.open("a.txt");
    CHECK(is_invalid(host, 0));
    CHECK(is_invalid(host, source));
    for (const rkpk_file handle :
         {rkpk_file{0xFFFFFFFFFFFFFFFF}, rkpk_file{0x123456789ABCDEF0}, file - 1, file + 1}) {
        CHECK(is_invalid(host, handle));
    }
    for (unsigned bit = 0; bit < 64; ++bit) {
        CHECK(is_invalid(host, file ^ (rkpk_file{1} << bit)));
    }
    CHECK(host.read(file, 0, 10).text == "text");
    CHECK(rkpk_file_close(host.context, file) == RKPK_OK);
}

TEST_CASE("open file rejects each old handle, also when its slot has a new file") {
    TestHost host;
    host.files.add("data/a.txt", "old");
    host.files.add("data/b.txt", "new");
    // All files have the same slot in the table.
    host.desc.max_open_files = 1;
    REQUIRE(host.create() == RKPK_OK);
    host.add_folder("data");
    std::vector<rkpk_file> old;
    for (int round = 0; round < 100; ++round) {
        const rkpk_file file = host.open("a.txt");
        REQUIRE(file != 0);
        CHECK(rkpk_file_close(host.context, file) == RKPK_OK);
        CHECK(is_invalid(host, file));
        old.push_back(file);
    }
    const rkpk_file file = host.open("b.txt");
    for (const rkpk_file handle : old) {
        CHECK(handle != file);
        CHECK(is_invalid(host, handle));
    }
    // The calls with the old handles did not close the new file.
    CHECK(host.read(file, 0, 10).text == "new");
    CHECK(rkpk_file_close(host.context, file) == RKPK_OK);
}
