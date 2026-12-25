#pragma once

#include "core/error.hpp"
#include "core/found_file.hpp"
#include "core/host_allocator.hpp"
#include "core/open_file_table.hpp"
#include "core/source_list.hpp"
#include "rakit_pack.h"

#include <cstddef>
#include <cstdint>
#include <expected>
#include <span>
#include <string_view>

namespace rakit::pack {

// The bytes of a loaded file. An empty file has no memory.
struct LoadedFile {
    const void* data = nullptr;
    std::size_t size = 0;
};

// The core of rkpk_context: a source list, the open files, and the memory and the
// file functions of the host.
//
// Many threads can call the const functions, open() and close() at the same
// time: they only read the source list and the file functions, and the table of
// open files is made for it. The other functions run alone.
class Context {
  public:
    // Makes a context in memory from `allocator`, with a table for
    // `max_open_files`, which is not 0.
    [[nodiscard]] static std::expected<Context*, Error>
    create(const HostAllocator& allocator, const rkpk_file_functions& files,
           const rkpk_lookup& lookup, std::uint32_t max_open_files) noexcept;
    // Gives Error::busy and changes nothing while a file is open.
    [[nodiscard]] static std::expected<void, Error> destroy(Context* context) noexcept;

    // A context that cannot open files, because its table has no slots. A host
    // gets its context from create().
    Context(const HostAllocator& allocator, const rkpk_file_functions& files,
            const rkpk_lookup& lookup) noexcept
        : allocator_(allocator), files_(files), lookup_(lookup), sources_(allocator),
          open_files_(allocator) {}

    [[nodiscard]] SourceList& sources() noexcept { return sources_; }
    // Removes a source, and closes its pack. Gives Error::busy and changes
    // nothing while a file of the source is open.
    [[nodiscard]] std::expected<void, Error> remove_source(rkpk_source source) noexcept;
    // The file functions of the host. They stay valid as long as the context.
    [[nodiscard]] const rkpk_file_functions& files() const noexcept { return files_; }

    // Loads the file at `path` from the last source that has it. The caller
    // gives the memory back with release(), when the file is not empty.
    [[nodiscard]] std::expected<LoadedFile, Error> load(std::string_view path) const noexcept;
    void release(const LoadedFile& file) const noexcept;

    // Opens the file that load() would load, and gives its handle.
    [[nodiscard]] std::expected<rkpk_file, Error> open(std::string_view path) noexcept;
    // The size of an open file at its open.
    [[nodiscard]] std::expected<std::uint64_t, Error> file_size(rkpk_file file) const noexcept;
    // Reads bytes at `position` of an open file into `buffer`, and gives their
    // number, which is smaller than the size of `buffer` at the end of the file.
    [[nodiscard]] std::expected<std::size_t, Error>
    read(rkpk_file file, std::uint64_t position, std::span<unsigned char> buffer) const noexcept;
    [[nodiscard]] std::expected<void, Error> close(rkpk_file file) noexcept;

    // Gives each file below `path` to `callback`, one time and in the order of
    // the paths, until it stops the list.
    [[nodiscard]] std::expected<void, Error>
    list(std::string_view path, rkpk_list_callback callback, void* user_data) const noexcept;

  private:
    // Finds the file at `path` in the last source that has it. All functions
    // that give a file use this search, so they always find the same one.
    // Makes no allocation.
    [[nodiscard]] std::expected<FoundFile, Error> search(std::string_view path) const noexcept;
    // Finds the file at `path`, which passed check_path() and has no start path,
    // in one source. Gives Error::not_found when the file is not there.
    // `later_sources` are the sources that the search tried before `source`, and
    // `given_path` is the path from the host, for the lookup callback.
    [[nodiscard]] std::expected<FoundFile, Error>
    search_source(const Source& source, std::span<const Source> later_sources,
                  std::string_view path, std::string_view given_path) const noexcept;

    HostAllocator allocator_;
    rkpk_file_functions files_;
    // Its callback can be null.
    rkpk_lookup lookup_;
    // After the file functions, which close its packs.
    SourceList sources_;
    OpenFileTable open_files_;
};

} // namespace rakit::pack
