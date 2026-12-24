#include "core/context.hpp"

#include "core/error.hpp"
#include "core/found_file.hpp"
#include "core/host_allocator.hpp"
#include "core/host_file.hpp"
#include "core/open_file_table.hpp"
#include "core/pack.hpp"
#include "core/pack_list.hpp"
#include "core/path.hpp"
#include "core/source_list.hpp"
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

// The place of a loose file: its folder, a "/" and its path. It is on the
// stack, so that a search makes no allocation.
class FilePlace {
  public:
    // `path` passed check_path(), and `folder` is the place of a source or a
    // part of it, which has its own limit, so the text always fits.
    FilePlace(std::string_view folder, std::string_view path) noexcept {
        append(folder);
        // On Linux, a "\" at the end is a part of the name. A folder with such
        // a name is so rare that all systems have the same rule.
        if (!folder.empty() && !folder.ends_with('/') && !folder.ends_with('\\')) {
            append("/");
        }
        append(path);
    }

    [[nodiscard]] std::string_view view() const noexcept { return {text_.data(), length_}; }

  private:
    void append(std::string_view text) noexcept {
        std::ranges::copy(text, text_.data() + length_);
        length_ += text.size();
    }

    std::array<char, std::size_t{RKPK_MAX_PLACE_LENGTH} + 1 + RKPK_MAX_PATH_LENGTH> text_{};
    std::size_t length_ = 0;
};

// True when `source` is a pack and one of `later_sources` is a pack with the
// same loose files. The search tried them for that pack already, so a second try
// would only cost time.
bool shares_loose_files(const Source& source, std::span<const Source> later_sources) noexcept {
    return source.pack != nullptr &&
           std::ranges::any_of(later_sources, [&](const Source& later) noexcept {
               return later.pack != nullptr && later.has_loose_files() &&
                      later.loose_folder() == source.loose_folder() &&
                      later.start_path() == source.start_path();
           });
}

// Finds the file at `path` in the pack of `source`.
std::expected<FoundFile, Error> find_in_pack(const Source& source, std::string_view path) noexcept {
    const std::expected<PackedFile, Error> packed = source.pack->list.find(path);
    if (!packed) {
        return std::unexpected(packed.error());
    }
    return FoundFile{
        .source = source.handle,
        .pack = source.pack,
        .loose_file = {},
        .position = packed->position,
        .size = packed->size,
        .checksum = packed->checksum,
        .has_checksum = (source.flags & RKPK_SOURCE_NO_CHECKSUM) == 0,
    };
}

} // namespace

std::expected<Context*, Error> Context::create(const HostAllocator& allocator,
                                               const rkpk_file_functions& files,
                                               std::uint32_t max_open_files) noexcept {
    const std::expected<Context*, Error> context =
        allocator.create<Context>(RKPK_MEMORY_TAG_CONTEXT, allocator, files);
    if (!context) {
        return context;
    }
    if (const std::expected<void, Error> made = (*context)->open_files_.make_slots(max_open_files);
        !made) {
        allocator.destroy(*context, RKPK_MEMORY_TAG_CONTEXT);
        return std::unexpected(made.error());
    }
    return context;
}

std::expected<void, Error> Context::destroy(Context* context) noexcept {
    if (context->open_files_.has_files()) {
        return std::unexpected(Error::busy);
    }
    context->allocator_.destroy(context, RKPK_MEMORY_TAG_CONTEXT);
    return {};
}

std::expected<void, Error> Context::remove_source(rkpk_source source) noexcept {
    // An open file has the handle of a source that is in the list, so a wrong
    // handle is never busy.
    if (open_files_.has_files_of(source)) {
        return std::unexpected(Error::busy);
    }
    return sources_.remove(source);
}

std::expected<LoadedFile, Error> Context::load(std::string_view path) const noexcept {
    const std::expected<FoundFile, Error> found = search(path);
    if (!found) {
        return std::unexpected(found.error());
    }
    // A program with 32 bits has no memory for such a file.
    if (found->size > std::numeric_limits<std::size_t>::max()) {
        return std::unexpected(Error::out_of_memory);
    }
    LoadedFile loaded{.data = nullptr, .size = static_cast<std::size_t>(found->size)};
    std::span<unsigned char> bytes;
    if (loaded.size > 0) {
        const std::expected<void*, Error> memory =
            allocator_.allocate_block(loaded.size, RKPK_FILE_ALIGNMENT, RKPK_MEMORY_TAG_FILE);
        if (!memory) {
            return std::unexpected(memory.error());
        }
        loaded.data = *memory;
        bytes = std::span(static_cast<unsigned char*>(*memory), loaded.size);
        const std::expected<void, Error> read = found->host_file().read_all(found->position, bytes);
        if (!read) {
            release(loaded);
            return std::unexpected(read.error());
        }
    }
    if (found->has_checksum && xxh64(bytes) != found->checksum) {
        // An empty file has no memory.
        if (loaded.data != nullptr) {
            release(loaded);
        }
        return std::unexpected(Error::checksum);
    }
    return loaded;
}

std::expected<FoundFile, Error> Context::search(std::string_view path) const noexcept {
    const std::expected<std::string_view, Error> checked = check_path(path);
    if (!checked) {
        return std::unexpected(checked.error());
    }
    const std::span<const Source> sources = sources_.span();
    for (std::size_t index = sources.size(); index > 0; --index) {
        const Source& source = sources[index - 1];
        const std::expected<std::string_view, Error> rest =
            remove_start_path(*checked, source.start_path());
        if (!rest) {
            continue;
        }
        std::expected<FoundFile, Error> file = search_source(source, sources.subspan(index), *rest);
        // Any other error stops the search: the game must see that the file of
        // the later source has a problem, not get an older file.
        if (file || file.error() != Error::not_found) {
            return file;
        }
    }
    return std::unexpected(Error::not_found);
}

std::expected<FoundFile, Error> Context::search_source(const Source& source,
                                                       std::span<const Source> later_sources,
                                                       std::string_view path) const noexcept {
    if (source.has_loose_files() && !shares_loose_files(source, later_sources)) {
        const FilePlace place(source.loose_folder(), path);
        std::expected<HostFile, Error> file = HostFile::open(files_, place.view());
        if (file) {
            const std::uint64_t size = file->size();
            return FoundFile{
                .source = source.handle,
                .loose_file = std::move(*file),
                .size = size,
            };
        }
        if (file.error() != Error::not_found) {
            return std::unexpected(file.error());
        }
    }
    if (source.pack != nullptr) {
        return find_in_pack(source, path);
    }
    return std::unexpected(Error::not_found);
}

void Context::release(const LoadedFile& file) const noexcept {
    // The memory came from the host allocator in load(): it is not const.
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-const-cast): the C API gives the bytes as const.
    allocator_.deallocate_block(const_cast<void*>(file.data), file.size, RKPK_FILE_ALIGNMENT,
                                RKPK_MEMORY_TAG_FILE);
}

std::expected<rkpk_file, Error> Context::open(std::string_view path) noexcept {
    // The search comes before the table: a path with no file then has its own
    // error also when the table is full, and a failed search never has a slot.
    std::expected<FoundFile, Error> found = search(path);
    if (!found) {
        return std::unexpected(found.error());
    }
    // When the table is full, a loose file closes here, with `found`.
    return open_files_.add(std::move(*found));
}

std::expected<std::uint64_t, Error> Context::file_size(rkpk_file file) const noexcept {
    const std::expected<const FoundFile*, Error> found = open_files_.find(file);
    if (!found) {
        return std::unexpected(found.error());
    }
    return (*found)->size;
}

std::expected<std::size_t, Error> Context::read(rkpk_file file, std::uint64_t position,
                                                std::span<unsigned char> buffer) const noexcept {
    const std::expected<const FoundFile*, Error> found = open_files_.find(file);
    if (!found) {
        return std::unexpected(found.error());
    }
    const FoundFile& from = **found;
    // Never more than the rest of the file, because the bytes of the next file
    // can come directly after it in a pack.
    const std::uint64_t rest = position < from.size ? from.size - position : 0;
    const auto count = static_cast<std::size_t>(std::min<std::uint64_t>(buffer.size(), rest));
    if (count == 0) {
        return 0;
    }
    // The sum cannot wrap around: the position is before the end of the file, and
    // the file is inside the pack.
    const std::expected<std::size_t, Error> read =
        from.host_file().read(from.position + position, buffer.first(count));
    // The file list says that the pack has these bytes, so the pack is damaged.
    // A loose file can become smaller at any time.
    if (read && *read < count && from.pack != nullptr) {
        return std::unexpected(Error::file_read);
    }
    return read;
}

std::expected<void, Error> Context::close(rkpk_file file) noexcept {
    return open_files_.close(file);
}

} // namespace rakit::pack
