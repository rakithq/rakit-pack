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

// One source of the source list: a folder.
struct Source {
    rkpk_source handle;
    // The place, in memory of the list.
    char* place;
    std::size_t place_length;
};

// The sources of a context, in the order in which the host added them. A
// search only reads the list.
class SourceList {
  public:
    explicit SourceList(const HostAllocator& allocator) noexcept
        : allocator_(allocator), sources_(allocator, RKPK_MEMORY_TAG_SOURCE) {}
    ~SourceList();
    SourceList(const SourceList&) = delete;
    SourceList& operator=(const SourceList&) = delete;
    SourceList(SourceList&&) = delete;
    SourceList& operator=(SourceList&&) = delete;

    // Adds a folder with a copy of `place` at the end of the list, and gives
    // its handle. On failure, the list does not change.
    [[nodiscard]] std::expected<rkpk_source, Error> add_folder(std::string_view place) noexcept;

    // Removes a source. Gives Error::invalid_handle for a handle that names no
    // source.
    [[nodiscard]] std::expected<void, Error> remove(rkpk_source handle) noexcept;

    [[nodiscard]] std::span<const Source> span() const noexcept { return sources_.span(); }

  private:
    HostAllocator allocator_;
    Array<Source> sources_;
    // The generation count of the handles: a handle is the number of sources
    // that the host added until then. 64 bits never run out, so an old handle
    // never names a new source.
    rkpk_source last_handle_ = 0;
};

} // namespace rakit::pack
