#pragma once

#include "core/error.hpp"
#include "core/host_allocator.hpp"
#include "core/host_file.hpp"
#include "core/pack_list.hpp"
#include "core/xxh64.hpp"
#include "rakit_pack.h"

#include <algorithm>
#include <cstdint>
#include <expected>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace rakit::pack::tool {

// The memory of the operating system for the core.
[[nodiscard]] HostAllocator heap_allocator() noexcept;

// The files of the operating system for the core. They stay valid until the
// end of the program.
[[nodiscard]] const rkpk_file_functions& desktop_files() noexcept;

// The reason for the user why the tool cannot read a file or a pack.
[[nodiscard]] std::string_view error_text(Error error) noexcept;

// An open pack that passed the checks of the library. It reads the bytes of
// the pack in parts, so that a pack needs only the memory for its file list,
// whatever the sizes in it say.
//
// The commands read a pack with this class and not through a source list: a
// source list can take a loose file next to the pack in place of the file in
// the pack, and would hide a damaged one.
class PackFile {
  public:
    // Opens the pack at `place`, which is UTF-8, and checks its header and its
    // file list.
    [[nodiscard]] static std::expected<PackFile, Error> open(std::string_view place);

    [[nodiscard]] const PackList& list() const noexcept { return list_; }
    [[nodiscard]] std::uint64_t size() const noexcept { return file_.size(); }
    [[nodiscard]] std::uint64_t list_position() const noexcept {
        return file_.size() - list_.size();
    }

    // Reads `size` bytes from `position`, and calls `use` with each part. When
    // `use` gives false, the read stops with no error.
    template <class Use>
    [[nodiscard]] std::expected<void, Error> read(std::uint64_t position, std::uint64_t size,
                                                  Use use) {
        while (size > 0) {
            const std::span<unsigned char> part = std::span(buffer_).first(
                static_cast<std::size_t>(std::min<std::uint64_t>(size, buffer_.size())));
            if (const std::expected<void, Error> read = file_.read_all(position, part); !read) {
                return read;
            }
            if (!use(std::span<const unsigned char>(part))) {
                return {};
            }
            position += part.size();
            size -= part.size();
        }
        return {};
    }

    // Reads a file of the pack in the same way, and then compares its checksum.
    // Gives Error::checksum when it is wrong: `use` got wrong bytes then.
    template <class Use>
    [[nodiscard]] std::expected<void, Error> read_file(const PackedFile& file, Use use) {
        Xxh64 checksum;
        bool is_complete = true;
        const std::expected<void, Error> read =
            this->read(file.position, file.size, [&](std::span<const unsigned char> part) {
                checksum.add(part);
                is_complete = use(part);
                return is_complete;
            });
        if (read && is_complete && checksum.value() != file.checksum) {
            return std::unexpected(Error::checksum);
        }
        return read;
    }

    // Reads a file of the pack only to compare its checksum.
    [[nodiscard]] std::expected<void, Error> check_file(const PackedFile& file) {
        return read_file(file, [](std::span<const unsigned char>) { return true; });
    }

  private:
    PackFile(HostFile&& file, PackList&& list);

    HostFile file_;
    PackList list_;
    std::vector<unsigned char> buffer_;
};

// Opens a pack for a command. Gives the reason for the user when it cannot.
[[nodiscard]] std::expected<PackFile, std::string> open_pack(const std::string& place);

} // namespace rakit::pack::tool
