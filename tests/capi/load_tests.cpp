#include "global_new_counter.hpp"
#include "rakit_pack.h"
#include "rakit_test.hpp"
#include "test_host.hpp"

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>
#include <string_view>

using rakit::test::TestHost;

namespace {

// Loads `path`, which must fail, give null and 0, and leave no memory and no
// open file.
rkpk_result load_fails_with(TestHost& host, std::string_view path) {
    const std::size_t before = host.allocator.live_allocations();
    const void* data = &host;
    std::size_t size = 7;
    const rkpk_result result = rkpk_file_load(host.context, path.data(), path.size(), &data, &size);
    CHECK(data == nullptr);
    CHECK(size == 0);
    CHECK(host.allocator.live_allocations() == before);
    CHECK(host.files.open_files() == 0);
    return result;
}

} // namespace

TEST_CASE("load gives all bytes of a file in one allocation, aligned to 64 bytes") {
    TestHost host;
    const std::string text("line\r\n\0end", 10);
    host.files.add("data/text/a.txt", text);
    REQUIRE(host.create() == RKPK_OK);
    host.add_folder("data");
    const std::size_t before = host.allocator.total_allocations();

    const void* data = nullptr;
    std::size_t size = 0;
    REQUIRE(rkpk_file_load(host.context, "text/a.txt", 10, &data, &size) == RKPK_OK);
    REQUIRE(data != nullptr);
    REQUIRE(size == 10);
    CHECK(std::memcmp(data, text.data(), 10) == 0);
    CHECK(reinterpret_cast<std::uintptr_t>(data) % 64 == 0);
    CHECK(host.allocator.total_allocations() == before + 1);
    CHECK(host.allocator.last_size() == 10);
    CHECK(host.allocator.live_allocations(RKPK_MEMORY_TAG_FILE) == 1);
    CHECK(host.files.open_files() == 0);

    CHECK(rkpk_file_release(host.context, data, size) == RKPK_OK);
    CHECK(host.allocator.live_allocations(RKPK_MEMORY_TAG_FILE) == 0);
    CHECK(host.allocator.errors() == 0);
}

TEST_CASE("load takes a path with a slash at the start as the same path") {
    TestHost host;
    host.files.add("data/a.txt", "text");
    REQUIRE(host.create() == RKPK_OK);
    host.add_folder("data");

    CHECK(host.load("/a.txt").text == "text");
    CHECK(host.files.last_place() == "data/a.txt");
}

TEST_CASE("load of an empty file gives null and size 0 with no allocation") {
    TestHost host;
    host.files.add("data/empty.txt", "");
    REQUIRE(host.create() == RKPK_OK);
    host.add_folder("data");
    const std::size_t before = host.allocator.total_allocations();

    const void* data = &host;
    std::size_t size = 7;
    CHECK(rkpk_file_load(host.context, "empty.txt", 9, &data, &size) == RKPK_OK);
    CHECK(data == nullptr);
    CHECK(size == 0);
    CHECK(host.allocator.total_allocations() == before);
    CHECK(host.files.open_files() == 0);
    CHECK(rkpk_file_release(host.context, data, size) == RKPK_OK);
}

TEST_CASE("load gives not found when no source has the file") {
    TestHost host;
    REQUIRE(host.create() == RKPK_OK);
    CHECK(load_fails_with(host, "a.txt") == RKPK_ERROR_NOT_FOUND);
    host.add_folder("data");
    host.add_folder("other");
    // A search allocates nothing, also not for a moment.
    const std::size_t before = host.allocator.total_allocations();
    CHECK(load_fails_with(host, "a.txt") == RKPK_ERROR_NOT_FOUND);
    CHECK(host.allocator.total_allocations() == before);
}

TEST_CASE("load gives another error for a file that does not open") {
    TestHost host;
    host.files.fail_open("data/locked.txt", RKPK_ERROR_FILE_READ);
    host.files.fail_open("data/memory.txt", RKPK_ERROR_OUT_OF_MEMORY);
    // A value that the file functions must not give counts as a read error.
    host.files.fail_open("data/other.txt", RKPK_ERROR_INVALID_HANDLE);
    host.files.fail_open("data/negative.txt", -1);
    REQUIRE(host.create() == RKPK_OK);
    host.add_folder("data");

    CHECK(load_fails_with(host, "locked.txt") == RKPK_ERROR_FILE_READ);
    CHECK(load_fails_with(host, "memory.txt") == RKPK_ERROR_OUT_OF_MEMORY);
    CHECK(load_fails_with(host, "other.txt") == RKPK_ERROR_FILE_READ);
    CHECK(load_fails_with(host, "negative.txt") == RKPK_ERROR_FILE_READ);
}

TEST_CASE("load searches the last source first, and only not found goes on") {
    TestHost host;
    host.files.add("one/a.txt", "one");
    host.files.add("one/b.txt", "one");
    host.files.add("two/a.txt", "two");
    host.files.add("one/locked.txt", "one");
    host.files.fail_open("two/locked.txt", RKPK_ERROR_FILE_READ);
    REQUIRE(host.create() == RKPK_OK);
    host.add_folder("one");
    host.add_folder("two");

    CHECK(host.load("a.txt").text == "two");
    CHECK(host.load("b.txt").text == "one");
    CHECK(load_fails_with(host, "locked.txt") == RKPK_ERROR_FILE_READ);
}

TEST_CASE("load reports a failed read and leaves no memory and no open file") {
    TestHost host;
    host.files.add("data/a.txt", "text");
    REQUIRE(host.create() == RKPK_OK);
    host.add_folder("data");

    host.files.fail_read("data/a.txt", RKPK_ERROR_FILE_READ);
    CHECK(load_fails_with(host, "a.txt") == RKPK_ERROR_FILE_READ);
    host.files.fail_read("data/a.txt", RKPK_ERROR_OUT_OF_MEMORY);
    CHECK(load_fails_with(host, "a.txt") == RKPK_ERROR_OUT_OF_MEMORY);
    // The file was open, so it is not missing.
    host.files.fail_read("data/a.txt", RKPK_ERROR_NOT_FOUND);
    CHECK(load_fails_with(host, "a.txt") == RKPK_ERROR_FILE_READ);
    CHECK(host.allocator.errors() == 0);
}

TEST_CASE("load fails when the file became smaller after the open") {
    TestHost host;
    host.files.add("data/a.txt", "a long text");
    REQUIRE(host.create() == RKPK_OK);
    host.add_folder("data");
    host.files.cut("data/a.txt", 4);

    CHECK(load_fails_with(host, "a.txt") == RKPK_ERROR_FILE_READ);
}

TEST_CASE("load reports a failed allocation and leaves no open file") {
    TestHost host;
    host.files.add("data/a.txt", "text");
    REQUIRE(host.create() == RKPK_OK);
    host.add_folder("data");

    host.allocator.fail_after(0);
    CHECK(load_fails_with(host, "a.txt") == RKPK_ERROR_OUT_OF_MEMORY);
    host.allocator.stop_failing();
    host.allocator.misalign(true);
    CHECK(load_fails_with(host, "a.txt") == RKPK_ERROR_INVALID_ARGUMENT);
    host.allocator.misalign(false);
    CHECK(host.load("a.txt").text == "text");
}

TEST_CASE("load rejects null arguments") {
    TestHost host;
    host.files.add("data/a.txt", "text");
    REQUIRE(host.create() == RKPK_OK);
    host.add_folder("data");
    const void* data = &host;
    std::size_t size = 7;

    CHECK(rkpk_file_load(nullptr, "a.txt", 5, &data, &size) == RKPK_ERROR_INVALID_ARGUMENT);
    CHECK(data == nullptr);
    CHECK(size == 0);
    data = &host;
    size = 7;
    CHECK(rkpk_file_load(host.context, nullptr, 5, &data, &size) == RKPK_ERROR_INVALID_ARGUMENT);
    CHECK(data == nullptr);
    CHECK(size == 0);
    size = 7;
    CHECK(rkpk_file_load(host.context, "a.txt", 5, nullptr, &size) == RKPK_ERROR_INVALID_ARGUMENT);
    CHECK(size == 0);
    data = &host;
    CHECK(rkpk_file_load(host.context, "a.txt", 5, &data, nullptr) == RKPK_ERROR_INVALID_ARGUMENT);
    CHECK(data == nullptr);
    CHECK(host.allocator.live_allocations(RKPK_MEMORY_TAG_FILE) == 0);
}

TEST_CASE("load gives an invalid path error and does not call the file functions") {
    TestHost host;
    REQUIRE(host.create() == RKPK_OK);
    host.add_folder("data");

    CHECK(load_fails_with(host, "../a.txt") == RKPK_ERROR_INVALID_PATH);
    CHECK(load_fails_with(host, "") == RKPK_ERROR_INVALID_PATH);
    CHECK(rkpk_file_load(host.context, nullptr, 0, nullptr, nullptr) ==
          RKPK_ERROR_INVALID_ARGUMENT);
    CHECK(load_fails_with(host, std::string_view()) == RKPK_ERROR_INVALID_PATH);
    CHECK(host.files.open_calls() == 0);
}

TEST_CASE("load takes the longest path in the longest place") {
    TestHost host;
    const std::string place(4096, 'p');
    const std::string path(1024, 'a');
    std::string full = place;
    full += '/';
    full += path;
    host.files.add(full, "text");
    REQUIRE(host.create() == RKPK_OK);
    host.add_folder(place);

    CHECK(host.load("/" + path).text == "text");
}

TEST_CASE("loaded bytes stay valid after the source is removed") {
    TestHost host;
    host.files.add("data/a.txt", "text");
    REQUIRE(host.create() == RKPK_OK);
    const rkpk_source source = host.add_folder("data");
    const void* data = nullptr;
    std::size_t size = 0;
    REQUIRE(rkpk_file_load(host.context, "a.txt", 5, &data, &size) == RKPK_OK);
    REQUIRE(rkpk_source_remove(host.context, source) == RKPK_OK);

    CHECK(std::memcmp(data, "text", 4) == 0);
    CHECK(rkpk_file_release(host.context, data, size) == RKPK_OK);
}

TEST_CASE("release takes null, and rejects a null context and bytes with size 0") {
    TestHost host;
    REQUIRE(host.create() == RKPK_OK);
    const char byte = 0;

    CHECK(rkpk_file_release(host.context, nullptr, 0) == RKPK_OK);
    CHECK(rkpk_file_release(nullptr, nullptr, 0) == RKPK_ERROR_INVALID_ARGUMENT);
    CHECK(rkpk_file_release(host.context, &byte, 0) == RKPK_ERROR_INVALID_ARGUMENT);
    CHECK(host.allocator.errors() == 0);
}

// The library uses only the allocator of the host (docs/c-api-rules.md, rule
// 7.2). The heap check finds heap calls in the object files; this test finds
// them at run time.
TEST_CASE("library does not call operator new") {
    TestHost host;
    host.files.add("data/a.txt", "text");
    const std::size_t before = rakit::test::global_new_calls();
    REQUIRE(host.create() == RKPK_OK);
    const rkpk_source source = host.add_folder("data");
    const void* data = nullptr;
    std::size_t size = 0;
    CHECK(rkpk_file_load(host.context, "a.txt", 5, &data, &size) == RKPK_OK);
    CHECK(rkpk_file_release(host.context, data, size) == RKPK_OK);
    CHECK(rkpk_source_remove(host.context, source) == RKPK_OK);
    host.destroy();
    CHECK(rakit::test::global_new_calls() == before);
}
