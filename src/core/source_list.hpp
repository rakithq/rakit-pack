#pragma once

#include "core/array.hpp"
#include "core/error.hpp"
#include "core/host_allocator.hpp"
#include "core/pack.hpp"
#include "rakit_pack.h"

#include <cstddef>
#include <expected>
#include <span>
#include <string_view>

namespace rakit::pack {

// One source of the source list: a pack or a folder.
struct Source {
    rkpk_source handle;
    // The place and then the start path, in one block of the list.
    char* text;
    std::size_t place_length;
    std::size_t start_path_length;
    // The open pack, in memory of the list. Null for a folder.
    Pack* pack;
    // RKPK_SOURCE_* bits.
    rkpk_source_flags flags;

    [[nodiscard]] std::string_view place() const noexcept { return {text, place_length}; }
    // False for a pack with RKPK_SOURCE_NO_LOOSE_FILES.
    [[nodiscard]] bool has_loose_files() const noexcept {
        return pack == nullptr || (flags & RKPK_SOURCE_NO_LOOSE_FILES) == 0;
    }
    // The folder where the loose files of the source are: the place of a
    // folder, or the folder that contains a pack. It is empty for the working
    // folder.
    [[nodiscard]] std::string_view loose_folder() const noexcept;
    // As check_folder_path() gives it.
    [[nodiscard]] std::string_view start_path() const noexcept {
        return {text + place_length, start_path_length};
    }
};

// The settings of a new source, which passed their checks. The list copies the
// texts.
struct SourceSettings {
    std::string_view place;
    std::string_view start_path;
    rkpk_source_flags flags;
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

    // Adds a folder at the end of the list, and gives its handle. On failure,
    // the list does not change.
    [[nodiscard]] std::expected<rkpk_source, Error>
    add_folder(const SourceSettings& settings) noexcept;

    // Opens and checks the pack at the place, and adds it as add_folder() does.
    // Gives the errors of HostFile::open() and PackList::read(), too. `files`
    // must stay valid while the pack is in the list.
    [[nodiscard]] std::expected<rkpk_source, Error>
    add_pack(const SourceSettings& settings, const rkpk_file_functions& files) noexcept;

    // Removes a source, and closes its pack. Gives Error::invalid_handle for a handle that names no
    // source.
    [[nodiscard]] std::expected<void, Error> remove(rkpk_source handle) noexcept;

    [[nodiscard]] std::span<const Source> span() const noexcept { return sources_.span(); }

  private:
    // Adds a source at the end of the list. On failure, the caller still owns
    // `pack`.
    [[nodiscard]] std::expected<rkpk_source, Error> add(const SourceSettings& settings,
                                                        Pack* pack) noexcept;
    // Gives the memory of a source back, and closes its pack.
    void release(const Source& source) const noexcept;

    HostAllocator allocator_;
    Array<Source> sources_;
    // The generation count of the handles: a handle is the number of sources
    // that the host added until then. 64 bits never run out, so an old handle
    // never names a new source.
    rkpk_source last_handle_ = 0;
};

} // namespace rakit::pack
