#pragma once

#include "core/array.hpp"
#include "core/error.hpp"
#include "core/host_allocator.hpp"
#include "rakit_pack.h"

#include <cstddef>
#include <expected>
#include <span>
#include <string_view>

namespace rakit::pack {

// The paths that a list collects before it gives the first one to the game, in
// memory from the host allocator. Each path has a "/" at its start, as the game
// gets it.
class PathList {
  public:
    explicit PathList(const HostAllocator& allocator) noexcept
        : text_(allocator, RKPK_MEMORY_TAG_LIST), entries_(allocator, RKPK_MEMORY_TAG_LIST) {}

    // Adds the file at `path` in the folder with the path `folder`, which can be
    // empty. A file whose full path breaks the path rules is left out, because
    // the game cannot load it.
    [[nodiscard]] std::expected<void, Error> add(std::string_view folder,
                                                 std::string_view path) noexcept;

    // Puts the paths in the order of their bytes, and removes a path that is
    // there more than one time.
    void sort() noexcept;

    [[nodiscard]] std::size_t size() const noexcept { return entries_.span().size(); }
    [[nodiscard]] std::string_view path(std::size_t index) const noexcept {
        return text_of(entries_.span()[index]);
    }

  private:
    // Where a path is in the text. The text moves when it grows, so an entry has
    // no pointer.
    struct Entry {
        std::size_t position;
        std::size_t length;
    };

    [[nodiscard]] std::string_view text_of(const Entry& entry) const noexcept {
        return {text_.span().data() + entry.position, entry.length};
    }

    // All paths, one after the other.
    Array<char> text_;
    Array<Entry> entries_;
};

} // namespace rakit::pack
