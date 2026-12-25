#pragma once

#include "core/error.hpp"
#include "core/host_allocator.hpp"
#include "core/host_file.hpp"

#include <cstddef>
#include <cstdint>
#include <expected>
#include <span>
#include <string_view>

namespace rakit::pack {

// A file in a pack, as the file list gives it.
struct PackedFile {
    // In memory of the list, with no "/" at the start.
    std::string_view path;
    std::uint64_t position;
    std::uint64_t size;
    std::uint64_t checksum;
};

// The file list of a pack, in memory of the host allocator. It passed all
// checks of docs/pack-format.md, so each path follows the path rules and each
// file is inside the pack. It never changes.
class PackList {
  public:
    // Reads the header and the file list of an open pack, and checks them.
    // Gives Error::invalid_pack when a check fails, and
    // Error::unsupported_pack for a format version or a compression that this
    // library does not know.
    [[nodiscard]] static std::expected<PackList, Error> read(const HostAllocator& allocator,
                                                             const HostFile& pack) noexcept;

    ~PackList();
    PackList(const PackList&) = delete;
    PackList& operator=(const PackList&) = delete;
    PackList(PackList&& other) noexcept;
    PackList& operator=(PackList&&) = delete;

    [[nodiscard]] std::uint32_t file_count() const noexcept { return file_count_; }
    // The size of the file list in the pack, where it is the last part.
    [[nodiscard]] std::size_t size() const noexcept { return bytes_.size(); }
    // The file at `index`, in the order of the paths.
    [[nodiscard]] PackedFile file(std::uint32_t index) const noexcept;

    // Finds the file with `path`, which has no "/" at the start. Gives
    // Error::not_found when the pack does not have it. Makes no allocation.
    [[nodiscard]] std::expected<PackedFile, Error> find(std::string_view path) const noexcept;

  private:
    PackList(const HostAllocator& allocator, std::uint32_t file_count) noexcept
        : allocator_(allocator), file_count_(file_count) {}

    HostAllocator allocator_;
    // The file list as it is in the pack: the entries, and then the paths. No
    // memory for an empty list and after a move.
    std::span<unsigned char> bytes_;
    std::uint32_t file_count_;
};

} // namespace rakit::pack
