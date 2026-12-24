#include "pack_fuzz.hpp"

#include "core/error.hpp"
#include "core/host_allocator.hpp"
#include "core/host_file.hpp"
#include "core/pack_list.hpp"
#include "core/path.hpp"
#include "core/xxh64.hpp"
#include "editable_pack.hpp"
#include "rakit_pack.h"
#include "test_host.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <limits>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace rakit::test {
namespace {

// The numbers are from the tables of docs/pack-format.md.
constexpr std::size_t header_size = 64;
constexpr std::size_t entry_size = 48;

constexpr std::string_view place = "test.rkpk";

std::uint64_t checksum_of(std::string_view bytes) {
    return pack::xxh64(
        std::span(reinterpret_cast<const unsigned char*>(bytes.data()), bytes.size()));
}

// A file of a pack that passed the checks of the reader.
struct ListedFile {
    std::string path;
    std::string bytes;
    bool has_right_checksum = false;
};

// What the reader says about a pack.
struct Listed {
    rkpk_result result = RKPK_OK;
    std::vector<ListedFile> files;
    // False when the list breaks a rule.
    bool passed = true;
};

// The result of the C API for an error that the reader can give for bytes in
// memory. Any other error is a mistake, and gives RKPK_OK.
rkpk_result expected_result(pack::Error error) {
    if (error == pack::Error::invalid_pack) {
        return RKPK_ERROR_INVALID_PACK;
    }
    return error == pack::Error::unsupported_pack ? RKPK_ERROR_UNSUPPORTED_PACK : RKPK_OK;
}

// Checks the header of a pack that the reader took.
bool check_header(const std::string& bytes) {
    if (bytes.size() < header_size) {
        return false;
    }
    const EditablePack pack(bytes);
    const auto list_position = pack.get<std::uint64_t>(8);
    return bytes.starts_with(std::string_view("RKPK\x01\0\0\0", 8)) &&
           list_position >= header_size && list_position % header_size == 0 &&
           list_position <= bytes.size() &&
           pack.get<std::uint64_t>(16) == bytes.size() - list_position;
}

// Checks each file of the list against the rules of the format, with none of
// the numbers that the reader worked out.
bool check_files(const pack::PackList& list, std::string_view bytes, Listed& listed) {
    std::uint64_t files_end = header_size;
    std::string_view last_path;
    for (std::uint32_t index = 0; index < list.file_count(); ++index) {
        const pack::PackedFile file = list.file(index);
        if (file.position < files_end || file.position > bytes.size() ||
            file.size > bytes.size() - file.position || file.position % header_size != 0) {
            return false;
        }
        const auto checked = pack::check_path(file.path);
        if (!checked || *checked != file.path || file.path <= last_path) {
            return false;
        }
        const auto found = list.find(file.path);
        if (!found || found->position != file.position || found->size != file.size) {
            return false;
        }
        const std::string_view file_bytes = bytes.substr(static_cast<std::size_t>(file.position),
                                                         static_cast<std::size_t>(file.size));
        listed.files.push_back({
            .path = std::string(file.path),
            .bytes = std::string(file_bytes),
            .has_right_checksum = checksum_of(file_bytes) == file.checksum,
        });
        files_end = file.position + file.size;
        last_path = file.path;
    }
    // No path of a pack has a zero byte.
    return !list.find(std::string_view("\0", 1)).has_value();
}

// Lists the files with the reader itself, because the C API has no list yet.
Listed list_files(const std::string& bytes) {
    CountingAllocator allocator;
    MemoryFiles files;
    files.add(std::string(place), bytes);
    const rkpk_file_functions functions = files.interface();
    Listed listed;
    {
        const std::expected<pack::HostFile, pack::Error> file =
            pack::HostFile::open(functions, place);
        const std::expected<pack::PackList, pack::Error> list =
            pack::PackList::read(pack::HostAllocator(allocator.interface()), *file);
        if (list) {
            listed.passed = check_header(bytes) && check_files(*list, bytes, listed);
        } else {
            listed.result = expected_result(list.error());
            listed.passed = listed.result != RKPK_OK;
        }
        // A wrong size in a pack must not become the size of an allocation.
        listed.passed = listed.passed && allocator.total_allocations() <= 1 &&
                        allocator.last_size() <= bytes.size();
    }
    listed.passed = listed.passed && allocator.live_allocations() == 0 && allocator.errors() == 0 &&
                    files.open_files() == 0;
    return listed;
}

// Opens a file of the pack and reads it in parts, which must have the bytes of
// the file and never a byte after them. A read makes no checksum test, so a file
// with a wrong checksum gives its bytes too.
bool read_file_parts(const TestHost& host, const ListedFile& file) {
    const rkpk_file open = host.open(file.path);
    std::uint64_t size = 0;
    if (open == 0 || rkpk_file_get_size(host.context, open, &size) != RKPK_OK ||
        size != file.bytes.size()) {
        return false;
    }
    // Not a multiple of the 64 bytes between the files, and only a few parts
    // for a large file.
    const std::size_t part_size = 37 + (file.bytes.size() / 8);
    std::string parts;
    bool passed = true;
    // The last part starts before the end and asks for more than the rest.
    for (std::uint64_t position = 0; position < size && passed; position += part_size) {
        const Loaded part = host.read(open, position, part_size);
        passed = part.result == RKPK_OK && part.text.size() <= size - position;
        parts += part.text;
    }
    // At the end of the file, after it, and where the sum with the position in
    // the pack would start again at 0.
    for (const std::uint64_t position :
         {size, size + 1, size + header_size, std::numeric_limits<std::uint64_t>::max()}) {
        const Loaded part = host.read(open, position, part_size);
        passed = passed && part.result == RKPK_OK && part.text.empty();
    }
    return passed && parts == file.bytes && rkpk_file_close(host.context, open) == RKPK_OK &&
           rkpk_file_close(host.context, open) == RKPK_ERROR_INVALID_HANDLE;
}

// Adds the pack, and loads and reads all of its files through the C API, which
// must agree with the list. A pack can have a file with the name of the pack itself, so
// without RKPK_SOURCE_NO_LOOSE_FILES the pack is its own loose file.
bool load_files(const std::string& bytes, const Listed& listed, rkpk_source_flags flags) {
    TestHost host;
    host.files.add(std::string(place), bytes);
    if (host.create() != RKPK_OK) {
        return false;
    }
    rkpk_source_desc desc{};
    desc.struct_size = sizeof(desc);
    desc.kind = RKPK_SOURCE_KIND_PACK;
    desc.place = place.data();
    desc.place_length = place.size();
    desc.flags = flags;
    rkpk_source source = 0;
    if (rkpk_source_add(host.context, &desc, &source) != listed.result) {
        return false;
    }
    const bool compares = (flags & RKPK_SOURCE_NO_CHECKSUM) == 0;
    const bool passed = std::ranges::all_of(listed.files, [&](const ListedFile& file) {
        if (!read_file_parts(host, file)) {
            return false;
        }
        const Loaded loaded = host.load(file.path);
        if (compares && !file.has_right_checksum) {
            return loaded.result == RKPK_ERROR_CHECKSUM && loaded.text.empty();
        }
        return loaded.result == RKPK_OK && loaded.text == file.bytes;
    });
    host.destroy();
    return passed && host.allocator.live_allocations() == 0 && host.allocator.errors() == 0 &&
           host.files.open_files() == 0;
}

bool check_once(const std::string& bytes) {
    const Listed listed = list_files(bytes);
    return listed.passed && load_files(bytes, listed, RKPK_SOURCE_NO_LOOSE_FILES) &&
           load_files(bytes, listed, RKPK_SOURCE_NO_LOOSE_FILES | RKPK_SOURCE_NO_CHECKSUM);
}

} // namespace

std::string repair_pack(std::string_view bytes, bool repair_size) {
    EditablePack pack{std::string(bytes)};
    if (bytes.size() < header_size) {
        return std::move(pack.bytes);
    }
    const auto list_position = pack.get<std::uint64_t>(8);
    if (list_position <= bytes.size()) {
        if (repair_size) {
            pack.set<std::uint64_t>(16, bytes.size() - list_position);
        }
        const std::size_t room = (bytes.size() - pack.list()) / entry_size;
        const std::size_t count = std::min<std::size_t>(room, pack.get<std::uint32_t>(24));
        for (std::size_t index = 0; index < count; ++index) {
            const std::size_t entry = pack.entry(index);
            const auto position = pack.get<std::uint64_t>(entry);
            const auto size = pack.get<std::uint64_t>(entry + 8);
            if (repair_size) {
                pack.set(entry + 16, size);
            }
            // Only a file before the list: a file in the list would change with
            // its own checksum.
            if (position <= list_position && size <= list_position - position) {
                pack.set(entry + 24, checksum_of(std::string_view(pack.bytes)
                                                     .substr(static_cast<std::size_t>(position),
                                                             static_cast<std::size_t>(size))));
            }
        }
        pack.seal();
    } else {
        pack.seal_header();
    }
    return std::move(pack.bytes);
}

bool check_pack_bytes(std::string_view bytes) {
    return check_once(std::string(bytes)) && check_once(repair_pack(bytes, false)) &&
           check_once(repair_pack(bytes, true));
}

} // namespace rakit::test
