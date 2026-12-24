// Tests of the pack reader: the bytes of a pack go in, and a list or an error
// comes out.
#include "core/error.hpp"
#include "core/host_allocator.hpp"
#include "core/host_file.hpp"
#include "core/pack_list.hpp"
#include "editable_pack.hpp"
#include "rakit_pack.h"
#include "rakit_test.hpp"
#include "stored_packs.hpp"
#include "test_host.hpp"

#include <cstddef>
#include <cstdint>
#include <expected>
#include <string>

using rakit::pack::Error;
using rakit::pack::HostAllocator;
using rakit::pack::HostFile;
using rakit::pack::PackedFile;
using rakit::pack::PackList;
using rakit::test::CountingAllocator;
using rakit::test::EditablePack;
using rakit::test::MemoryFiles;
using rakit::test::read_packs_file;
using rakit::test::version_1_files;

namespace {

// Reads packs from memory.
class Reader {
  public:
    [[nodiscard]] std::expected<PackList, Error> read(const std::string& bytes) {
        files_.add("test.rkpk", bytes);
        const std::expected<HostFile, Error> pack = HostFile::open(functions_, "test.rkpk");
        return PackList::read(HostAllocator(allocator_.interface()), *pack);
    }

    [[nodiscard]] CountingAllocator& allocator() noexcept { return allocator_; }

  private:
    CountingAllocator allocator_;
    MemoryFiles files_;
    rkpk_file_functions functions_ = files_.interface();
};

EditablePack stored_pack() {
    return EditablePack(read_packs_file("version-1.rkpk"));
}

// Reads a broken pack, which must give an error and keep no memory.
Error refusal(const std::string& bytes) {
    Reader reader;
    const std::expected<PackList, Error> list = reader.read(bytes);
    CHECK(!list.has_value());
    CHECK(reader.allocator().live_allocations() == 0);
    CHECK(reader.allocator().errors() == 0);
    // Error::not_found is never the answer of the reader.
    return list ? Error::not_found : list.error();
}

// The error for the stored pack after a change of one field, with the two
// checksums made right again.
template <class T> Error refusal_with(std::size_t position, T value) {
    EditablePack pack = stored_pack();
    CHECK(pack.get<T>(position) != value);
    pack.set(position, value);
    pack.seal();
    return refusal(pack.bytes);
}

} // namespace

TEST_CASE("pack reader gives the files of the stored pack in their order") {
    Reader reader;
    const std::expected<PackList, Error> list = reader.read(read_packs_file("version-1.rkpk"));
    REQUIRE(list.has_value());
    REQUIRE(list->file_count() == version_1_files.size());
    for (std::uint32_t index = 0; index < list->file_count(); ++index) {
        const PackedFile file = list->file(index);
        CHECK(file.path == version_1_files.at(index).path);
        CHECK(file.position == version_1_files.at(index).position);
        CHECK(file.size == version_1_files.at(index).size);
    }
    // XXH64 of no bytes.
    CHECK(list->file(4).checksum == 0xEF46DB3751D8E999U);
}

TEST_CASE("pack reader refuses a file that is not a pack") {
    CHECK(refusal("") == Error::invalid_pack);
    CHECK(refusal("RKPK") == Error::invalid_pack);
    CHECK(refusal(std::string(500, 'x')) == Error::invalid_pack);
    CHECK(refusal_with<std::uint32_t>(0, 0x4B504B53) == Error::invalid_pack);
    // A pack that ends in its header.
    CHECK(refusal(stored_pack().bytes.substr(0, 63)) == Error::invalid_pack);
}

// A newer format can have another header, so nothing after the version counts.
TEST_CASE("pack reader gives another error for an unknown format version") {
    CHECK(refusal_with<std::uint32_t>(4, 2) == Error::unsupported_pack);
    CHECK(refusal_with<std::uint32_t>(4, 0) == Error::unsupported_pack);
    EditablePack pack = stored_pack();
    pack.set<std::uint32_t>(4, 2);
    CHECK(refusal(pack.bytes) == Error::unsupported_pack);
    CHECK(refusal(pack.bytes.substr(0, 8)) == Error::unsupported_pack);
}

// The header of a newer format can be shorter or longer, and can have any
// fields and no checksum. Only the mark and the version keep their places.
TEST_CASE("pack reader knows a newer format also when its header has another layout") {
    for (const char version : {'\x02', '\x7F', '\xFF'}) {
        const std::string start = std::string("RKPK") + version + std::string(3, '\0');
        for (const std::size_t rest : {0U, 1U, 24U, 55U, 56U, 57U, 120U, 5000U}) {
            CHECK(refusal(start + std::string(rest, '\0')) == Error::unsupported_pack);
            CHECK(refusal(start + std::string(rest, '\xFF')) == Error::unsupported_pack);
        }
    }
    // Each byte of the version counts.
    CHECK(refusal(std::string("RKPK\x01\0\0\x01", 8)) == Error::unsupported_pack);
}

TEST_CASE("pack reader refuses a wrong checksum of the header and of the file list") {
    // The checksum of the list is a field of the header, so a change of it
    // breaks the header too.
    EditablePack header = stored_pack();
    header.set<std::uint64_t>(56, header.get<std::uint64_t>(56) ^ 1U);
    CHECK(refusal(header.bytes) == Error::invalid_pack);
    // The checksum of the first file is no other rule of the list.
    EditablePack list = stored_pack();
    const std::size_t checksum = list.entry(0) + 24;
    list.set<std::uint64_t>(checksum, list.get<std::uint64_t>(checksum) ^ 1U);
    CHECK(refusal(list.bytes) == Error::invalid_pack);
}

TEST_CASE("pack reader refuses a reserved field that is not 0") {
    CHECK(refusal_with<std::uint32_t>(28, 1) == Error::invalid_pack);
    CHECK(refusal_with<std::uint64_t>(40, 1) == Error::invalid_pack);
    CHECK(refusal_with<std::uint64_t>(48, 1U << 31U) == Error::invalid_pack);
    CHECK(refusal_with<std::uint64_t>(stored_pack().entry(8) + 40, 1) == Error::invalid_pack);
}

// The sizes in a broken pack can be any number, so they must not become the
// size of an allocation.
TEST_CASE("pack reader checks the place of the file list before it asks for memory") {
    struct Place {
        std::uint64_t position;
        std::uint64_t size;
    };
    const std::uint64_t file_size = stored_pack().bytes.size();
    const auto position = stored_pack().get<std::uint64_t>(8);
    const auto size = stored_pack().get<std::uint64_t>(16);
    constexpr std::uint64_t largest = ~std::uint64_t{0};
    for (const Place& place : {
             Place{.position = position, .size = size + 1},
             Place{.position = position, .size = size - 1},
             Place{.position = position, .size = largest},
             // The sum wraps around to the size of the file.
             Place{.position = position + 640, .size = size - 640},
             Place{.position = largest - 63, .size = file_size + 64},
             // After the end of the file.
             Place{.position = position + 640, .size = 0},
             // In the header, and not a multiple of 64.
             Place{.position = 0, .size = file_size},
             Place{.position = position + 4, .size = size - 4},
         }) {
        EditablePack pack = stored_pack();
        pack.set(8, place.position);
        pack.set(16, place.size);
        pack.seal_header();
        Reader reader;
        const std::expected<PackList, Error> list = reader.read(pack.bytes);
        REQUIRE(!list.has_value());
        CHECK(list.error() == Error::invalid_pack);
        CHECK(reader.allocator().total_allocations() == 0);
    }
}

TEST_CASE("pack reader refuses more files than the file list has room for") {
    for (const std::uint32_t count : {std::uint32_t{11}, ~std::uint32_t{0}}) {
        EditablePack pack = stored_pack();
        pack.set(24, count);
        pack.seal_header();
        CHECK(refusal(pack.bytes) == Error::invalid_pack);
    }
    // Bytes of a path as an entry, and an entry as bytes of a path.
    CHECK(refusal_with<std::uint32_t>(24, 10) == Error::invalid_pack);
    CHECK(refusal_with<std::uint32_t>(24, 8) == Error::invalid_pack);
    CHECK(refusal_with<std::uint32_t>(24, 0) == Error::invalid_pack);
}

TEST_CASE("pack reader refuses a file at a wrong position") {
    const EditablePack pack = stored_pack();
    // In the header, before the end of the file before it, not a multiple of
    // 64, and after the start of the file list.
    CHECK(refusal_with<std::uint64_t>(pack.entry(0), 0) == Error::invalid_pack);
    CHECK(refusal_with<std::uint64_t>(pack.entry(1), 64) == Error::invalid_pack);
    CHECK(refusal_with<std::uint64_t>(pack.entry(1), 130) == Error::invalid_pack);
    CHECK(refusal_with<std::uint64_t>(pack.entry(8), 832) == Error::invalid_pack);
    CHECK(refusal_with<std::uint64_t>(pack.entry(8), ~std::uint64_t{63}) == Error::invalid_pack);
}

TEST_CASE("pack reader refuses a file that ends after the start of the file list") {
    for (const std::uint64_t size : {std::uint64_t{65}, ~std::uint64_t{0}, ~std::uint64_t{703}}) {
        EditablePack pack = stored_pack();
        pack.set(pack.entry(8) + 8, size);
        pack.set(pack.entry(8) + 16, size);
        pack.seal();
        CHECK(refusal(pack.bytes) == Error::invalid_pack);
    }
}

TEST_CASE("pack reader refuses two different sizes of a file with no compression") {
    CHECK(refusal_with<std::uint64_t>(stored_pack().entry(0) + 16, 50) == Error::invalid_pack);
}

TEST_CASE("pack reader gives another error for an unknown compression") {
    CHECK(refusal_with<std::uint16_t>(stored_pack().entry(3) + 38, 1) == Error::unsupported_pack);
    // A compressed file has two sizes.
    EditablePack pack = stored_pack();
    pack.set<std::uint16_t>(pack.entry(3) + 38, 7);
    pack.set<std::uint64_t>(pack.entry(3) + 16, 5000);
    pack.seal();
    CHECK(refusal(pack.bytes) == Error::unsupported_pack);
}

TEST_CASE("pack reader refuses path bytes with a gap, an overlap or a rest") {
    const EditablePack pack = stored_pack();
    CHECK(refusal_with<std::uint32_t>(pack.entry(0) + 32, 1) == Error::invalid_pack);
    CHECK(refusal_with<std::uint32_t>(pack.entry(1) + 32, 4) == Error::invalid_pack);
    CHECK(refusal_with<std::uint32_t>(pack.entry(1) + 32, ~std::uint32_t{0}) ==
          Error::invalid_pack);
    // The last path ends too early and too late.
    CHECK(refusal_with<std::uint16_t>(pack.entry(8) + 36, 13) == Error::invalid_pack);
    CHECK(refusal_with<std::uint16_t>(pack.entry(8) + 36, 15) == Error::invalid_pack);
    CHECK(refusal_with<std::uint16_t>(pack.entry(8) + 36, 0xFFFF) == Error::invalid_pack);
}

TEST_CASE("pack reader refuses a path that breaks the path rules") {
    // "B.txt", "a-b.txt" and "a/b.txt" with one other byte. The order of the
    // paths stays right.
    const std::size_t paths = stored_pack().entry(9);
    CHECK(refusal_with<unsigned char>(paths + 1, '\\') == Error::invalid_pack);
    CHECK(refusal_with<unsigned char>(paths + 1, 0xFF) == Error::invalid_pack);
    CHECK(refusal_with<unsigned char>(paths + 4, 0) == Error::invalid_pack);
    CHECK(refusal_with<unsigned char>(paths + 19, '/') == Error::invalid_pack);
    // The library takes a "/" at the start of a path of the game, but a path
    // in the list has none.
    CHECK(refusal_with<unsigned char>(paths, '/') == Error::invalid_pack);
    CHECK(refusal_with<unsigned char>(paths + 1, ':') == Error::invalid_pack);
}

// The tool makes files with the paths of a pack, so ".." must not get through.
TEST_CASE("pack reader refuses a path with a part that names another folder") {
    const std::size_t paths = stored_pack().entry(9);
    for (const char* path : {"../ab", "./abc", "B/../", "B/..a/..", "B/."}) {
        EditablePack pack = stored_pack();
        // The path of the first file has another length, so all paths move.
        const std::string text(path);
        pack.bytes.replace(paths, 5, text);
        pack.set(pack.entry(0) + 36, static_cast<std::uint16_t>(text.size()));
        for (std::size_t index = 1; index < version_1_files.size(); ++index) {
            const std::size_t position = pack.entry(index) + 32;
            pack.set(position, static_cast<std::uint32_t>(pack.get<std::uint32_t>(position) +
                                                          text.size() - 5));
        }
        pack.set<std::uint64_t>(16, pack.bytes.size() - pack.list());
        pack.seal();
        CHECK(refusal(pack.bytes) == Error::invalid_pack);
    }
}

TEST_CASE("pack reader takes a path of 1024 bytes, and refuses an empty and a longer one") {
    const auto with_last_path = [](std::size_t length) {
        EditablePack pack = stored_pack();
        // "text/lines.txt" has 14 bytes.
        pack.bytes.append(length - 14, 'a');
        pack.set(pack.entry(8) + 36, static_cast<std::uint16_t>(length));
        pack.set<std::uint64_t>(16, pack.bytes.size() - pack.list());
        pack.seal();
        return pack.bytes;
    };
    Reader reader;
    CHECK(reader.read(with_last_path(1024)).has_value());
    CHECK(refusal(with_last_path(1025)) == Error::invalid_pack);
    CHECK(refusal(with_last_path(65'535)) == Error::invalid_pack);

    // The second path takes the bytes of the first one, which is then empty.
    EditablePack empty = stored_pack();
    empty.set<std::uint16_t>(empty.entry(0) + 36, 0);
    empty.set<std::uint32_t>(empty.entry(1) + 32, 0);
    empty.set<std::uint16_t>(empty.entry(1) + 36, 12);
    empty.seal();
    CHECK(refusal(empty.bytes) == Error::invalid_pack);
}

TEST_CASE("pack reader refuses paths that are not in their order") {
    // "B.txt" becomes "b.txt", which is after "a-b.txt".
    CHECK(refusal_with<unsigned char>(stored_pack().entry(9), 'b') == Error::invalid_pack);
    // "a-b.txt" and "a.txt" become "a-b.tt" two times.
    EditablePack equal = stored_pack();
    equal.bytes.replace(equal.entry(9) + 5, 12, "a-b.tta-b.tt");
    equal.set<std::uint16_t>(equal.entry(1) + 36, 6);
    equal.set<std::uint32_t>(equal.entry(2) + 32, 11);
    equal.set<std::uint16_t>(equal.entry(2) + 36, 6);
    equal.seal();
    CHECK(refusal(equal.bytes) == Error::invalid_pack);
}

TEST_CASE("pack reader takes a pack with no files") {
    // The header is all of it: the list starts at 64 and is empty.
    EditablePack pack(std::string(64, '\0'));
    pack.bytes.replace(0, 4, "RKPK");
    pack.set<std::uint32_t>(4, 1);
    pack.set<std::uint64_t>(8, 64);
    pack.seal();
    Reader reader;
    const std::expected<PackList, Error> list = reader.read(pack.bytes);
    REQUIRE(list.has_value());
    CHECK(list->file_count() == 0);
    const std::expected<PackedFile, Error> file = list->find("a.txt");
    CHECK(!file && file.error() == Error::not_found);
    CHECK(reader.allocator().total_allocations() == 0);
}

TEST_CASE("pack reader finds each path and only the paths of the list") {
    Reader reader;
    const std::expected<PackList, Error> list = reader.read(read_packs_file("version-1.rkpk"));
    REQUIRE(list.has_value());
    const std::size_t before = reader.allocator().total_allocations();
    for (const auto& expected : version_1_files) {
        const std::expected<PackedFile, Error> file = list->find(expected.path);
        REQUIRE(file.has_value());
        CHECK(file->path == expected.path);
        CHECK(file->position == expected.position);
        CHECK(file->size == expected.size);
    }
    // Before the first path, after the last one, between two, the start of a
    // path, a longer path, a folder and other letters.
    for (const char* path : {"A.txt", "z.txt", "b.txt", "a", "a.txt2", "sound", "A-B.txt"}) {
        const std::expected<PackedFile, Error> file = list->find(path);
        CHECK(!file && file.error() == Error::not_found);
    }
    CHECK(reader.allocator().total_allocations() == before);
}

TEST_CASE("pack reader keeps the errors of the host and gives its memory back") {
    const std::string bytes = read_packs_file("version-1.rkpk");
    Reader reader;
    reader.allocator().fail_after(0);
    const std::expected<PackList, Error> no_memory = reader.read(bytes);
    CHECK(!no_memory && no_memory.error() == Error::out_of_memory);
    reader.allocator().stop_failing();
    const std::expected<PackList, Error> list = reader.read(bytes);
    CHECK(list.has_value());
    CHECK(reader.allocator().live_allocations() == 1);
}
