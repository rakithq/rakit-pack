#include "core/pack_list.hpp"

#include "core/error.hpp"
#include "core/host_allocator.hpp"
#include "core/host_file.hpp"
#include "core/little_endian.hpp"
#include "core/pack_format.hpp"
#include "core/path.hpp"
#include "core/xxh64.hpp"
#include "rakit_pack.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <limits>
#include <span>
#include <string_view>
#include <utility>

namespace rakit::pack {
namespace {

using HeaderBytes = std::array<unsigned char, format::header::size>;

// What the header says about the file list.
struct Header {
    std::uint64_t list_position;
    std::uint64_t list_size;
    std::uint64_t list_checksum;
    std::uint32_t file_count;
};

// An entry of the file list, as it is in the pack.
struct Entry {
    std::uint64_t position;
    std::uint64_t packed_size;
    std::uint64_t full_size;
    std::uint64_t checksum;
    std::uint32_t path_position;
    std::uint16_t path_length;
    std::uint16_t compression;
    std::uint64_t reserved;
};

// Reads the header of an open pack, and checks all that it can check with no
// file list.
std::expected<Header, Error> read_header(const HostFile& pack) noexcept {
    HeaderBytes bytes{};
    const auto size = static_cast<std::size_t>(std::min<std::uint64_t>(pack.size(), bytes.size()));
    if (const std::expected<void, Error> read = pack.read_all(0, std::span(bytes).first(size));
        !read) {
        return std::unexpected(read.error());
    }
    // The version comes directly after the mark: a newer format can have
    // another header.
    namespace field = format::header;
    if (size < field::version + sizeof(format::version) ||
        !std::ranges::equal(std::span(bytes).first<format::mark.size()>(), format::mark)) {
        return std::unexpected(Error::invalid_pack);
    }
    if (read_little_endian<std::uint32_t>(bytes.data() + field::version) != format::version) {
        return std::unexpected(Error::unsupported_pack);
    }
    if (size < bytes.size() ||
        read_little_endian<std::uint64_t>(bytes.data() + field::checksum) !=
            xxh64(std::span(bytes).first<field::checksum>()) ||
        read_little_endian<std::uint32_t>(bytes.data() + field::reserved_1) != 0 ||
        read_little_endian<std::uint64_t>(bytes.data() + field::reserved_2) != 0 ||
        read_little_endian<std::uint64_t>(bytes.data() + field::reserved_3) != 0) {
        return std::unexpected(Error::invalid_pack);
    }
    const Header header{
        .list_position = read_little_endian<std::uint64_t>(bytes.data() + field::list_position),
        .list_size = read_little_endian<std::uint64_t>(bytes.data() + field::list_size),
        .list_checksum = read_little_endian<std::uint64_t>(bytes.data() + field::list_checksum),
        .file_count = read_little_endian<std::uint32_t>(bytes.data() + field::file_count),
    };
    // The pack ends at the end of the list. The subtraction cannot wrap around,
    // but the sum of the position and the size could.
    if (header.list_position < field::size || header.list_position % format::alignment != 0 ||
        header.list_position > pack.size() ||
        header.list_size != pack.size() - header.list_position ||
        header.list_size / format::entry::size < header.file_count) {
        return std::unexpected(Error::invalid_pack);
    }
    return header;
}

// The entry at `index` of a file list. The list has room for it.
Entry read_entry(std::span<const unsigned char> list, std::uint32_t index) noexcept {
    namespace field = format::entry;
    const unsigned char* bytes = list.data() + (std::size_t{index} * field::size);
    return Entry{
        .position = read_little_endian<std::uint64_t>(bytes + field::position),
        .packed_size = read_little_endian<std::uint64_t>(bytes + field::packed_size),
        .full_size = read_little_endian<std::uint64_t>(bytes + field::full_size),
        .checksum = read_little_endian<std::uint64_t>(bytes + field::checksum),
        .path_position = read_little_endian<std::uint32_t>(bytes + field::path_position),
        .path_length = read_little_endian<std::uint16_t>(bytes + field::path_length),
        .compression = read_little_endian<std::uint16_t>(bytes + field::compression),
        .reserved = read_little_endian<std::uint64_t>(bytes + field::reserved),
    };
}

// The bytes of all paths, after the entries.
std::string_view path_bytes(std::span<const unsigned char> list,
                            std::uint32_t file_count) noexcept {
    const auto bytes = list.subspan(std::size_t{file_count} * format::entry::size);
    return {reinterpret_cast<const char*>(bytes.data()), bytes.size()};
}

// Checks each entry and all path bytes. The bytes of `list` have the checksum
// of the header, and there is room for all entries.
std::expected<void, Error> check_list(const Header& header,
                                      std::span<const unsigned char> list) noexcept {
    const std::string_view paths = path_bytes(list, header.file_count);
    // Where the file and the path before this entry end, and that path.
    std::uint64_t files_end = format::header::size;
    std::size_t paths_end = 0;
    std::string_view last_path;
    for (std::uint32_t index = 0; index < header.file_count; ++index) {
        const Entry entry = read_entry(list, index);
        // The first two lines make sure that no subtraction wraps around.
        if (entry.reserved != 0 || entry.position % format::alignment != 0 ||
            entry.position < files_end || entry.position > header.list_position ||
            entry.packed_size > header.list_position - entry.position ||
            entry.path_position != paths_end || entry.path_length > paths.size() - paths_end) {
            return std::unexpected(Error::invalid_pack);
        }
        const std::string_view path = paths.substr(paths_end, entry.path_length);
        // The rules let a path of the game start with "/", but not this one.
        // An empty path breaks the rules, so the first path is never equal to
        // the empty text before it.
        const std::expected<std::string_view, Error> checked = check_path(path);
        if (!checked || checked->size() != path.size() || path <= last_path) {
            return std::unexpected(Error::invalid_pack);
        }
        if (entry.compression != format::no_compression) {
            return std::unexpected(Error::unsupported_pack);
        }
        if (entry.full_size != entry.packed_size) {
            return std::unexpected(Error::invalid_pack);
        }
        files_end = entry.position + entry.packed_size;
        paths_end += path.size();
        last_path = path;
    }
    if (paths_end != paths.size()) {
        return std::unexpected(Error::invalid_pack);
    }
    return {};
}

} // namespace

std::expected<PackList, Error> PackList::read(const HostAllocator& allocator,
                                              const HostFile& pack) noexcept {
    const std::expected<Header, Error> header = read_header(pack);
    if (!header) {
        return std::unexpected(header.error());
    }
    // A program with 32 bits has no memory for such a list.
    if (header->list_size > std::numeric_limits<std::size_t>::max()) {
        return std::unexpected(Error::out_of_memory);
    }
    PackList list(allocator, header->file_count);
    if (const auto size = static_cast<std::size_t>(header->list_size); size > 0) {
        const std::expected<unsigned char*, Error> memory =
            allocator.allocate_array<unsigned char>(size, RKPK_MEMORY_TAG_SOURCE);
        if (!memory) {
            return std::unexpected(memory.error());
        }
        list.bytes_ = std::span(*memory, size);
        if (const std::expected<void, Error> read =
                pack.read_all(header->list_position, list.bytes_);
            !read) {
            return std::unexpected(read.error());
        }
    }
    if (xxh64(list.bytes_) != header->list_checksum) {
        return std::unexpected(Error::invalid_pack);
    }
    if (const std::expected<void, Error> checked = check_list(*header, list.bytes_); !checked) {
        return std::unexpected(checked.error());
    }
    return list;
}

PackList::~PackList() {
    if (!bytes_.empty()) {
        allocator_.deallocate_array(bytes_.data(), bytes_.size(), RKPK_MEMORY_TAG_SOURCE);
    }
}

PackList::PackList(PackList&& other) noexcept
    : allocator_(other.allocator_), bytes_(std::exchange(other.bytes_, {})),
      file_count_(std::exchange(other.file_count_, 0)) {}

PackedFile PackList::file(std::uint32_t index) const noexcept {
    const Entry entry = read_entry(bytes_, index);
    return PackedFile{
        .path = path_bytes(bytes_, file_count_).substr(entry.path_position, entry.path_length),
        .position = entry.position,
        .size = entry.packed_size,
        .checksum = entry.checksum,
    };
}

std::expected<PackedFile, Error> PackList::find(std::string_view path) const noexcept {
    // The paths are in their order, so each step halves the part of the list
    // that can have the path.
    std::uint32_t first = 0;
    std::uint32_t last = file_count_;
    while (first < last) {
        const std::uint32_t middle = first + ((last - first) / 2);
        const PackedFile candidate = file(middle);
        const int order = candidate.path.compare(path);
        if (order == 0) {
            return candidate;
        }
        if (order < 0) {
            first = middle + 1;
        } else {
            last = middle;
        }
    }
    return std::unexpected(Error::not_found);
}

} // namespace rakit::pack
