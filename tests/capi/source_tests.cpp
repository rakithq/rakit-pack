#include "made_pack.hpp"
#include "rakit_pack.h"
#include "rakit_test.hpp"
#include "test_host.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <string>
#include <string_view>
#include <vector>

using rakit::test::make_pack;
using rakit::test::TestHost;

namespace {

rkpk_source_desc folder_desc(std::string_view place) {
    rkpk_source_desc desc{};
    desc.struct_size = sizeof(desc);
    desc.kind = RKPK_SOURCE_KIND_FOLDER;
    desc.place = place.data();
    desc.place_length = place.size();
    return desc;
}

// Adds a source, which must fail, give the handle 0 and keep no memory.
rkpk_result add_fails_with(TestHost& host, const rkpk_source_desc& desc) {
    const std::size_t before = host.allocator.live_allocations();
    rkpk_source source = 7;
    const rkpk_result result = rkpk_source_add(host.context, &desc, &source);
    CHECK(source == 0);
    CHECK(host.allocator.live_allocations() == before);
    return result;
}

} // namespace

TEST_CASE("source add gives a new handle for each source") {
    TestHost host;
    REQUIRE(host.create() == RKPK_OK);
    const rkpk_source first = host.add_folder("data");
    const rkpk_source second = host.add_folder("data");

    CHECK(first != 0);
    CHECK(second != 0);
    CHECK(first != second);
}

TEST_CASE("source remove takes the files of a folder away") {
    TestHost host;
    host.files.add("data/a.txt", "text");
    REQUIRE(host.create() == RKPK_OK);
    const rkpk_source source = host.add_folder("data");
    REQUIRE(host.load("a.txt").result == RKPK_OK);

    CHECK(rkpk_source_remove(host.context, source) == RKPK_OK);
    CHECK(host.load("a.txt").result == RKPK_ERROR_NOT_FOUND);
}

TEST_CASE("source remove rejects an old handle, also after a new source") {
    TestHost host;
    host.files.add("data/a.txt", "text");
    REQUIRE(host.create() == RKPK_OK);
    const rkpk_source old = host.add_folder("data");
    REQUIRE(rkpk_source_remove(host.context, old) == RKPK_OK);

    CHECK(rkpk_source_remove(host.context, old) == RKPK_ERROR_INVALID_HANDLE);
    host.add_folder("data");
    CHECK(rkpk_source_remove(host.context, old) == RKPK_ERROR_INVALID_HANDLE);
    CHECK(host.load("a.txt").result == RKPK_OK);
}

TEST_CASE("source add never gives a handle again") {
    TestHost host;
    REQUIRE(host.create() == RKPK_OK);
    host.add_folder("data");
    std::vector<rkpk_source> old;
    for (int round = 0; round < 5; ++round) {
        const rkpk_source source = host.add_folder("data");
        CHECK(std::ranges::find(old, source) == old.end());
        old.push_back(source);
        CHECK(rkpk_source_remove(host.context, source) == RKPK_OK);
    }
}

TEST_CASE("source remove rejects 0, an unknown handle and a null context") {
    TestHost host;
    REQUIRE(host.create() == RKPK_OK);
    const rkpk_source source = host.add_folder("data");

    CHECK(rkpk_source_remove(host.context, 0) == RKPK_ERROR_INVALID_HANDLE);
    CHECK(rkpk_source_remove(host.context, source + 1) == RKPK_ERROR_INVALID_HANDLE);
    CHECK(rkpk_source_remove(nullptr, source) == RKPK_ERROR_INVALID_ARGUMENT);
}

TEST_CASE("source remove keeps the other sources and their order") {
    TestHost host;
    host.files.add("one/a.txt", "one");
    host.files.add("two/a.txt", "two");
    host.files.add("three/a.txt", "three");
    REQUIRE(host.create() == RKPK_OK);
    host.add_folder("one");
    const rkpk_source two = host.add_folder("two");
    const rkpk_source three = host.add_folder("three");
    CHECK(host.load("a.txt").text == "three");

    CHECK(rkpk_source_remove(host.context, two) == RKPK_OK);
    CHECK(host.load("a.txt").text == "three");
    CHECK(rkpk_source_remove(host.context, three) == RKPK_OK);
    CHECK(host.load("a.txt").text == "one");
}

TEST_CASE("source remove of the first source keeps all sources after it") {
    TestHost host;
    host.files.add("two/a.txt", "two");
    host.files.add("two/b.txt", "two");
    host.files.add("three/a.txt", "three");
    REQUIRE(host.create() == RKPK_OK);
    const rkpk_source one = host.add_folder("one");
    host.add_folder("two");
    host.add_folder("three");

    CHECK(rkpk_source_remove(host.context, one) == RKPK_OK);
    CHECK(host.load("a.txt").text == "three");
    CHECK(host.load("b.txt").text == "two");
}

TEST_CASE("source remove gives the memory of the place back") {
    TestHost host;
    REQUIRE(host.create() == RKPK_OK);
    // The list keeps its own memory, so the first source shows its size.
    REQUIRE(rkpk_source_remove(host.context, host.add_folder("data")) == RKPK_OK);
    const std::size_t before = host.allocator.live_allocations();
    const rkpk_source source = host.add_folder("data");
    CHECK(host.allocator.live_allocations() == before + 1);

    CHECK(rkpk_source_remove(host.context, source) == RKPK_OK);
    CHECK(host.allocator.live_allocations() == before);
    CHECK(host.allocator.errors() == 0);
}

TEST_CASE("source add copies the place") {
    TestHost host;
    host.files.add("data/a.txt", "text");
    REQUIRE(host.create() == RKPK_OK);
    std::string place = "data";
    host.add_folder(place);
    place = "none";

    CHECK(host.load("a.txt").text == "text");
}

TEST_CASE("source add rejects null arguments") {
    TestHost host;
    REQUIRE(host.create() == RKPK_OK);
    const rkpk_source_desc desc = folder_desc("data");
    rkpk_source source = 7;

    CHECK(rkpk_source_add(nullptr, &desc, &source) == RKPK_ERROR_INVALID_ARGUMENT);
    CHECK(source == 0);
    source = 7;
    CHECK(rkpk_source_add(host.context, nullptr, &source) == RKPK_ERROR_INVALID_ARGUMENT);
    CHECK(source == 0);
    CHECK(rkpk_source_add(host.context, &desc, nullptr) == RKPK_ERROR_INVALID_ARGUMENT);
    CHECK(host.allocator.live_allocations(RKPK_MEMORY_TAG_SOURCE) == 0);
}

TEST_CASE("source add copies the start path") {
    TestHost host;
    host.files.add("data/a.txt", "text");
    REQUIRE(host.create() == RKPK_OK);
    std::string start_path = "player";
    host.add_folder("data", start_path);
    start_path = "nobody";

    CHECK(host.load("player/a.txt").text == "text");
}

TEST_CASE("source add gives an invalid path error for a bad start path") {
    TestHost host;
    host.files.add("base.rkpk", "not a pack");
    REQUIRE(host.create() == RKPK_OK);
    const std::string too_long(1025, 'a');
    for (const std::string_view start_path : {
             std::string_view("../player"),
             std::string_view("a//b"),
             std::string_view("player//"),
             std::string_view("//"),
             std::string_view("C:"),
             std::string_view("a\\b"),
             std::string_view("a\0b", 3),
             std::string_view("\xFF"),
             std::string_view(too_long),
         }) {
        rkpk_source_desc desc = folder_desc("base.rkpk");
        desc.start_path = start_path.data();
        desc.start_path_length = start_path.size();
        CHECK(add_fails_with(host, desc) == RKPK_ERROR_INVALID_PATH);
        desc.kind = RKPK_SOURCE_KIND_PACK;
        CHECK(add_fails_with(host, desc) == RKPK_ERROR_INVALID_PATH);
    }
    // The library looks at the description before it opens the pack.
    CHECK(host.files.open_calls() == 0);
}

// A wrong length must give an error, as for a place, and no read of the text.
TEST_CASE("source add does not read a start path with a much too large length") {
    TestHost host;
    REQUIRE(host.create() == RKPK_OK);
    rkpk_source_desc desc = folder_desc("data");
    desc.start_path = "player";
    desc.start_path_length = std::numeric_limits<std::size_t>::max() / 2;
    CHECK(add_fails_with(host, desc) == RKPK_ERROR_INVALID_PATH);
}

TEST_CASE("source add rejects a null start path with a length") {
    TestHost host;
    REQUIRE(host.create() == RKPK_OK);
    rkpk_source_desc desc = folder_desc("data");
    desc.start_path_length = 6;
    CHECK(add_fails_with(host, desc) == RKPK_ERROR_INVALID_ARGUMENT);
}

TEST_CASE("source add rejects a wrong struct size") {
    TestHost host;
    REQUIRE(host.create() == RKPK_OK);
    rkpk_source_desc desc = folder_desc("data");
    for (const std::size_t size :
         {std::size_t{0}, sizeof(rkpk_source_desc) - 1, sizeof(rkpk_source_desc) + 1}) {
        desc.struct_size = static_cast<std::uint32_t>(size);
        CHECK(add_fails_with(host, desc) == RKPK_ERROR_INVALID_STRUCT_SIZE);
    }
}

TEST_CASE("source add rejects an unknown kind") {
    TestHost host;
    REQUIRE(host.create() == RKPK_OK);
    rkpk_source_desc desc = folder_desc("data");
    desc.kind = 0;
    CHECK(add_fails_with(host, desc) == RKPK_ERROR_INVALID_ARGUMENT);
    desc.kind = 99;
    CHECK(add_fails_with(host, desc) == RKPK_ERROR_INVALID_ARGUMENT);
}

TEST_CASE("source add takes a place of 1 to 4096 bytes") {
    TestHost host;
    REQUIRE(host.create() == RKPK_OK);
    const std::string longest(4096, 'p');
    host.files.add(longest + "/a.txt", "text");
    host.files.add("d/b.txt", "text");

    CHECK(host.add_folder(longest) != 0);
    CHECK(host.load("a.txt").text == "text");
    CHECK(host.add_folder("d") != 0);
    CHECK(host.load("b.txt").text == "text");

    CHECK(add_fails_with(host, folder_desc("")) == RKPK_ERROR_INVALID_ARGUMENT);
    CHECK(add_fails_with(host, folder_desc(longest + "p")) == RKPK_ERROR_INVALID_ARGUMENT);
    rkpk_source_desc null_place = folder_desc("data");
    null_place.place = nullptr;
    CHECK(add_fails_with(host, null_place) == RKPK_ERROR_INVALID_ARGUMENT);
}

// The path rules are for paths in a source, not for its place.
TEST_CASE("source add takes a place that breaks the path rules") {
    TestHost host;
    host.files.add(R"(C:\game\..\data/a.txt)", "text");
    REQUIRE(host.create() == RKPK_OK);
    host.add_folder(R"(C:\game\..\data)");

    CHECK(host.load("a.txt").text == "text");
}

TEST_CASE("source with a separator at the end of its place gets no second one") {
    TestHost host;
    host.files.add("data/a.txt", "slash");
    host.files.add("data\\b.txt", "backslash");
    host.files.add("/c.txt", "root");
    REQUIRE(host.create() == RKPK_OK);
    host.add_folder("data/");
    host.add_folder("data\\");
    host.add_folder("/");

    CHECK(host.load("a.txt").text == "slash");
    CHECK(host.load("b.txt").text == "backslash");
    CHECK(host.load("c.txt").text == "root");
}

TEST_CASE("source add reports each failed allocation and changes nothing") {
    TestHost host;
    host.files.add("data/a.txt", "text");
    REQUIRE(host.create() == RKPK_OK);
    host.add_folder("data");
    // Enough sources that the list must grow at least once more.
    std::size_t failures = 0;
    for (int count = 0; count < 40; ++count) {
        for (std::size_t allowed = 0; allowed < 2; ++allowed) {
            host.allocator.fail_after(allowed);
            const std::size_t before = host.allocator.live_allocations();
            const rkpk_source_desc desc = folder_desc("other");
            rkpk_source source = 7;
            const rkpk_result result = rkpk_source_add(host.context, &desc, &source);
            host.allocator.stop_failing();
            if (result == RKPK_OK) {
                break;
            }
            ++failures;
            CHECK(result == RKPK_ERROR_OUT_OF_MEMORY);
            CHECK(source == 0);
            CHECK(host.allocator.live_allocations() == before);
            CHECK(host.load("a.txt").text == "text");
        }
    }
    // One failure for the place of each source, and more for the list.
    CHECK(failures > 40);
    CHECK(host.allocator.errors() == 0);
}

// The loose file next to a pack is a file of the pack.
TEST_CASE("source remove is busy while a file of the source is open, and changes nothing") {
    TestHost host;
    host.files.add("game/base.rkpk", make_pack({{"packed.txt", "packed"}}));
    host.files.add("game/loose.txt", "loose");
    host.files.add("mod/folder.txt", "folder");
    REQUIRE(host.create() == RKPK_OK);
    const rkpk_source folder = host.add_folder("mod");
    const rkpk_source pack = host.add_pack("game/base.rkpk");
    const auto check_busy = [&host](std::string_view path, rkpk_source source) {
        const rkpk_file file = host.open(path);
        const std::size_t memory = host.allocator.live_allocations();
        CHECK(rkpk_source_remove(host.context, source) == RKPK_ERROR_BUSY);
        CHECK(host.allocator.live_allocations() == memory);
        CHECK(host.read(file, 0, 3).text == path.substr(0, 3));
        CHECK(host.load(path).result == RKPK_OK);
        // A wrong handle has its own error also now.
        CHECK(rkpk_source_remove(host.context, 0) == RKPK_ERROR_INVALID_HANDLE);
        CHECK(rkpk_file_close(host.context, file) == RKPK_OK);
    };

    check_busy("packed.txt", pack);
    check_busy("loose.txt", pack);
    check_busy("folder.txt", folder);
    CHECK(rkpk_source_remove(host.context, pack) == RKPK_OK);
    CHECK(rkpk_source_remove(host.context, folder) == RKPK_OK);
    CHECK(host.files.open_files() == 0);
}

TEST_CASE("source remove works while only files of other sources are open") {
    TestHost host;
    host.files.add("base.rkpk", make_pack({{"a.txt", "pack"}}));
    host.files.add("mod/b.txt", "folder");
    REQUIRE(host.create() == RKPK_OK);
    const rkpk_source first = host.add_folder("first");
    const rkpk_source pack = host.add_pack("base.rkpk");
    const rkpk_source folder = host.add_folder("mod");
    const rkpk_file from_pack = host.open("a.txt");
    const rkpk_file from_folder = host.open("b.txt");

    CHECK(rkpk_source_remove(host.context, first) == RKPK_OK);
    CHECK(host.read(from_pack, 0, 10).text == "pack");
    CHECK(host.read(from_folder, 0, 10).text == "folder");
    CHECK(rkpk_file_close(host.context, from_folder) == RKPK_OK);
    CHECK(rkpk_source_remove(host.context, pack) == RKPK_ERROR_BUSY);
    CHECK(rkpk_source_remove(host.context, folder) == RKPK_OK);
    CHECK(host.read(from_pack, 0, 10).text == "pack");
    CHECK(rkpk_file_close(host.context, from_pack) == RKPK_OK);
    CHECK(rkpk_source_remove(host.context, pack) == RKPK_OK);
}
