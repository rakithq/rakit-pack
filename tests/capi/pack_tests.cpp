// Tests of a pack as a source, with the stored pack of tests/packs.
#include "editable_pack.hpp"
#include "global_new_counter.hpp"
#include "rakit_pack.h"
#include "rakit_test.hpp"
#include "stored_packs.hpp"
#include "test_host.hpp"

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>
#include <string_view>
#include <utility>

using rakit::test::EditablePack;
using rakit::test::Loaded;
using rakit::test::read_packs_file;
using rakit::test::TestHost;
using rakit::test::version_1_files;

namespace {

std::string stored_pack() {
    return read_packs_file("version-1.rkpk");
}

// The stored pack with another byte in "a.txt".
std::string damaged_pack() {
    std::string bytes = stored_pack();
    bytes.at(192) = 'A';
    return bytes;
}

// Adds a pack, which must fail, give the handle 0, and keep no memory and no
// open file.
rkpk_result add_fails_with(TestHost& host, std::string_view place, rkpk_source_flags flags = 0) {
    rkpk_source_desc desc{};
    desc.struct_size = sizeof(desc);
    desc.kind = RKPK_SOURCE_KIND_PACK;
    desc.place = place.data();
    desc.place_length = place.size();
    desc.flags = flags;
    const std::size_t memory = host.allocator.live_allocations();
    const std::size_t files = host.files.open_files();
    rkpk_source source = 7;
    const rkpk_result result = rkpk_source_add(host.context, &desc, &source);
    CHECK(source == 0);
    CHECK(host.allocator.live_allocations() == memory);
    CHECK(host.allocator.errors() == 0);
    CHECK(host.files.open_files() == files);
    return result;
}

} // namespace

TEST_CASE("pack gives the same bytes as its folder for each file") {
    TestHost packed;
    packed.files.add("game/base.rkpk", stored_pack());
    REQUIRE(packed.create() == RKPK_OK);
    REQUIRE(packed.add_pack("game/base.rkpk") != 0);
    TestHost loose;
    for (const auto& file : version_1_files) {
        loose.files.add("data/" + std::string(file.path),
                        read_packs_file("version-1/" + std::string(file.path)));
    }
    REQUIRE(loose.create() == RKPK_OK);
    loose.add_folder("data");

    for (const auto& file : version_1_files) {
        const Loaded from_pack = packed.load(file.path);
        const Loaded from_folder = loose.load(file.path);
        CHECK(from_pack.result == RKPK_OK);
        CHECK(from_folder.result == RKPK_OK);
        CHECK(from_pack.text.size() == file.size);
        CHECK(from_pack.text == from_folder.text);
    }
    CHECK(packed.load("/a/b.txt").text == "A file in a folder.\n");
}

TEST_CASE("pack load makes one allocation, and a search makes none") {
    TestHost host;
    host.files.add("base.rkpk", stored_pack());
    REQUIRE(host.create() == RKPK_OK);
    host.add_pack("base.rkpk");
    const std::size_t before = host.allocator.total_allocations();

    CHECK(host.load("missing.txt").result == RKPK_ERROR_NOT_FOUND);
    CHECK(host.allocator.total_allocations() == before);

    const void* data = nullptr;
    std::size_t size = 0;
    REQUIRE(rkpk_file_load(host.context, "a.txt", 5, &data, &size) == RKPK_OK);
    CHECK(host.allocator.total_allocations() == before + 1);
    CHECK(host.allocator.last_size() == 28);
    CHECK(host.allocator.live_allocations(RKPK_MEMORY_TAG_FILE) == 1);
    CHECK(reinterpret_cast<std::uintptr_t>(data) % 64 == 0);
    CHECK(rkpk_file_release(host.context, data, size) == RKPK_OK);
    CHECK(host.allocator.live_allocations(RKPK_MEMORY_TAG_FILE) == 0);
    CHECK(host.allocator.errors() == 0);

    // An empty file has no memory.
    data = &host;
    size = 7;
    CHECK(rkpk_file_load(host.context, "empty.bin", 9, &data, &size) == RKPK_OK);
    CHECK(data == nullptr);
    CHECK(size == 0);
    CHECK(host.allocator.total_allocations() == before + 1);
}

TEST_CASE("pack stays open while its source exists") {
    TestHost host;
    host.files.add("base.rkpk", stored_pack());
    REQUIRE(host.create() == RKPK_OK);
    // With no loose files, each open is an open of the pack.
    const rkpk_source source = host.add_pack("base.rkpk", RKPK_SOURCE_NO_LOOSE_FILES);
    CHECK(host.files.open_files() == 1);
    CHECK(host.files.open_calls() == 1);
    CHECK(host.load("a.txt").result == RKPK_OK);
    CHECK(host.load("a/b.txt").result == RKPK_OK);
    // A load does not open the pack again.
    CHECK(host.files.open_calls() == 1);

    CHECK(rkpk_source_remove(host.context, source) == RKPK_OK);
    CHECK(host.files.open_files() == 0);
    CHECK(host.load("a.txt").result == RKPK_ERROR_NOT_FOUND);

    host.add_pack("base.rkpk");
    host.add_pack("base.rkpk");
    CHECK(host.files.open_files() == 2);
    host.destroy();
    CHECK(host.files.open_files() == 0);
    CHECK(host.allocator.live_allocations() == 0);
    CHECK(host.allocator.errors() == 0);
}

TEST_CASE("pack and folder follow the order of the source list") {
    TestHost host;
    host.files.add("base.rkpk", stored_pack());
    host.files.add("patch/a.txt", "patch");
    REQUIRE(host.create() == RKPK_OK);
    host.add_pack("base.rkpk");
    const rkpk_source patch = host.add_folder("patch");
    CHECK(host.load("a.txt").text == "patch");
    CHECK(host.load("a/b.txt").text == "A file in a folder.\n");

    CHECK(rkpk_source_remove(host.context, patch) == RKPK_OK);
    CHECK(host.load("a.txt").text == "a.txt comes before a/b.txt.\n");
    host.add_folder("patch");
    host.add_pack("base.rkpk");
    CHECK(host.load("a.txt").text == "a.txt comes before a/b.txt.\n");
}

TEST_CASE("pack load gives a checksum error and no bytes for a damaged file") {
    TestHost host;
    host.files.add("base.rkpk", damaged_pack());
    host.files.add("data/a.txt", "older");
    REQUIRE(host.create() == RKPK_OK);
    host.add_folder("data");
    REQUIRE(host.add_pack("base.rkpk") != 0);

    const void* data = &host;
    std::size_t size = 7;
    // The search does not go on to the older file.
    CHECK(rkpk_file_load(host.context, "a.txt", 5, &data, &size) == RKPK_ERROR_CHECKSUM);
    CHECK(data == nullptr);
    CHECK(size == 0);
    CHECK(host.allocator.live_allocations(RKPK_MEMORY_TAG_FILE) == 0);
    CHECK(host.allocator.errors() == 0);
    CHECK(host.load("a-b.txt").result == RKPK_OK);
}

// An empty file has no memory to give back.
TEST_CASE("pack load gives a checksum error for an empty file with a wrong checksum") {
    EditablePack pack(stored_pack());
    pack.set<std::uint64_t>(pack.entry(4) + 24, 1);
    pack.seal();
    TestHost host;
    host.files.add("base.rkpk", pack.bytes);
    REQUIRE(host.create() == RKPK_OK);
    REQUIRE(host.add_pack("base.rkpk") != 0);

    CHECK(host.load("empty.bin").result == RKPK_ERROR_CHECKSUM);
    CHECK(host.allocator.errors() == 0);
}

TEST_CASE("pack with the no checksum flag gives the bytes of a damaged file") {
    TestHost host;
    host.files.add("base.rkpk", damaged_pack());
    REQUIRE(host.create() == RKPK_OK);
    REQUIRE(host.add_pack("base.rkpk", RKPK_SOURCE_NO_CHECKSUM) != 0);

    const Loaded loaded = host.load("a.txt");
    CHECK(loaded.result == RKPK_OK);
    CHECK(loaded.text == "A.txt comes before a/b.txt.\n");
    // The flag is for the loads: the pack itself must still pass its checks.
    std::string broken = stored_pack();
    broken.back() = 'T';
    host.files.add("broken.rkpk", broken);
    CHECK(add_fails_with(host, "broken.rkpk", RKPK_SOURCE_NO_CHECKSUM) == RKPK_ERROR_INVALID_PACK);
}

TEST_CASE("pack add gives an error for a missing, broken or newer pack") {
    TestHost host;
    host.files.add("text.rkpk", "not a pack, but a text that is longer than a header of 64 bytes");
    std::string newer = stored_pack();
    newer.at(4) = 2;
    host.files.add("newer.rkpk", newer);
    host.files.fail_open("locked.rkpk", RKPK_ERROR_FILE_READ);
    REQUIRE(host.create() == RKPK_OK);

    CHECK(add_fails_with(host, "missing.rkpk") == RKPK_ERROR_NOT_FOUND);
    CHECK(add_fails_with(host, "text.rkpk") == RKPK_ERROR_INVALID_PACK);
    CHECK(add_fails_with(host, "newer.rkpk") == RKPK_ERROR_UNSUPPORTED_PACK);
    CHECK(add_fails_with(host, "locked.rkpk") == RKPK_ERROR_FILE_READ);
}

// A newer pack is not a broken one: the game can then ask for an update.
TEST_CASE("pack add tells a newer pack from a broken one") {
    TestHost host;
    REQUIRE(host.create() == RKPK_OK);
    const auto result_for = [&host](std::string bytes) {
        host.files.add("test.rkpk", std::move(bytes));
        return add_fails_with(host, "test.rkpk");
    };
    // The header of a newer format can be shorter or longer, with other fields.
    const std::string newer("RKPK\x02\0\0\0", 8);
    CHECK(result_for(newer) == RKPK_ERROR_UNSUPPORTED_PACK);
    CHECK(result_for(newer + std::string(24, '\xFF')) == RKPK_ERROR_UNSUPPORTED_PACK);
    CHECK(result_for(newer + std::string(500, '\xFF')) == RKPK_ERROR_UNSUPPORTED_PACK);
    // An unknown compression of one file.
    EditablePack compressed(stored_pack());
    compressed.set<std::uint16_t>(compressed.entry(3) + 38, 1);
    compressed.set<std::uint64_t>(compressed.entry(3) + 16, 5000);
    compressed.seal();
    CHECK(result_for(compressed.bytes) == RKPK_ERROR_UNSUPPORTED_PACK);

    // A broken header, a broken file list and a pack that was cut.
    std::string header = stored_pack();
    header.at(40) = 1;
    CHECK(result_for(header) == RKPK_ERROR_INVALID_PACK);
    EditablePack list(stored_pack());
    list.set<std::uint64_t>(list.entry(1), 0);
    list.seal();
    CHECK(result_for(list.bytes) == RKPK_ERROR_INVALID_PACK);
    for (const std::size_t size : {0U, 8U, 63U, 64U, 1000U, 1283U}) {
        CHECK(result_for(stored_pack().substr(0, size)) == RKPK_ERROR_INVALID_PACK);
    }
}

TEST_CASE("pack add reports a failed read of the header and of the file list") {
    TestHost host;
    host.files.add("unread.rkpk", stored_pack());
    host.files.fail_read("unread.rkpk", RKPK_ERROR_FILE_READ);
    host.files.add("cut.rkpk", stored_pack());
    host.files.cut("cut.rkpk", 1000);
    REQUIRE(host.create() == RKPK_OK);

    CHECK(add_fails_with(host, "unread.rkpk") == RKPK_ERROR_FILE_READ);
    CHECK(add_fails_with(host, "cut.rkpk") == RKPK_ERROR_FILE_READ);
}

TEST_CASE("pack add reports each failed allocation and changes nothing") {
    TestHost host;
    host.files.add("base.rkpk", stored_pack());
    REQUIRE(host.create() == RKPK_OK);
    std::size_t allowed = 0;
    for (; allowed < 10; ++allowed) {
        host.allocator.fail_after(allowed);
        if (host.add_pack("base.rkpk") != 0) {
            break;
        }
        host.allocator.fail_after(allowed);
        CHECK(add_fails_with(host, "base.rkpk") == RKPK_ERROR_OUT_OF_MEMORY);
        CHECK(host.allocator.live_allocations(RKPK_MEMORY_TAG_SOURCE) == 0);
    }
    host.allocator.stop_failing();
    // The list of the pack, its place and the source list need memory.
    CHECK(allowed >= 3);
    CHECK(host.load("a.txt").result == RKPK_OK);
}

TEST_CASE("pack load reports a failed read and a failed allocation") {
    TestHost host;
    host.files.add("base.rkpk", stored_pack());
    REQUIRE(host.create() == RKPK_OK);
    host.add_pack("base.rkpk");

    host.allocator.fail_after(0);
    CHECK(host.load("a.txt").result == RKPK_ERROR_OUT_OF_MEMORY);
    host.allocator.stop_failing();
    host.files.fail_read("base.rkpk", RKPK_ERROR_FILE_READ);
    CHECK(host.load("a.txt").result == RKPK_ERROR_FILE_READ);
    CHECK(host.allocator.live_allocations(RKPK_MEMORY_TAG_FILE) == 0);
    host.files.fail_read("base.rkpk", RKPK_OK);
    CHECK(host.load("a.txt").result == RKPK_OK);
}

TEST_CASE("source add rejects an unknown flag, and a folder takes the pack flags") {
    TestHost host;
    host.files.add("base.rkpk", stored_pack());
    host.files.add("data/a.txt", "text");
    REQUIRE(host.create() == RKPK_OK);
    CHECK(add_fails_with(host, "base.rkpk", 1U << 31U) == RKPK_ERROR_INVALID_ARGUMENT);
    CHECK(add_fails_with(host, "base.rkpk", RKPK_SOURCE_NO_CHECKSUM | 4U) ==
          RKPK_ERROR_INVALID_ARGUMENT);

    rkpk_source_desc folder{};
    folder.struct_size = sizeof(folder);
    folder.kind = RKPK_SOURCE_KIND_FOLDER;
    folder.place = "data";
    folder.place_length = 4;
    folder.flags = RKPK_SOURCE_NO_CHECKSUM | RKPK_SOURCE_NO_LOOSE_FILES;
    rkpk_source source = 0;
    CHECK(rkpk_source_add(host.context, &folder, &source) == RKPK_OK);
    CHECK(host.load("a.txt").text == "text");
    folder.flags = 1U << 31U;
    CHECK(rkpk_source_add(host.context, &folder, &source) == RKPK_ERROR_INVALID_ARGUMENT);
}

TEST_CASE("pack does not call operator new") {
    TestHost host;
    host.files.add("base.rkpk", stored_pack());
    REQUIRE(host.create() == RKPK_OK);
    const std::size_t before = rakit::test::global_new_calls();
    const rkpk_source source = host.add_pack("base.rkpk");
    const void* data = nullptr;
    std::size_t size = 0;
    CHECK(rkpk_file_load(host.context, "a.txt", 5, &data, &size) == RKPK_OK);
    CHECK(rkpk_file_release(host.context, data, size) == RKPK_OK);
    CHECK(rkpk_source_remove(host.context, source) == RKPK_OK);
    CHECK(rakit::test::global_new_calls() == before);
}
