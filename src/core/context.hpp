#pragma once

#include "core/error.hpp"
#include "core/host_allocator.hpp"
#include "core/source_list.hpp"
#include "rakit_pack.h"

#include <cstddef>
#include <expected>
#include <span>
#include <string_view>

namespace rakit::pack {

// The bytes of a loaded file. An empty file has no memory.
struct LoadedFile {
    const void* data = nullptr;
    std::size_t size = 0;
};

// The core of rkpk_context: a source list, and the memory and the files of the
// host.
class Context {
  public:
    // Makes a context in memory from `allocator`.
    [[nodiscard]] static std::expected<Context*, Error>
    create(const HostAllocator& allocator, const rkpk_file_functions& files) noexcept;
    static void destroy(Context* context) noexcept;

    // Use create(): the constructor is public only for the allocator.
    Context(const HostAllocator& allocator, const rkpk_file_functions& files) noexcept
        : allocator_(allocator), files_(files), sources_(allocator) {}

    [[nodiscard]] SourceList& sources() noexcept { return sources_; }
    // The file functions of the host. They stay valid as long as the context.
    [[nodiscard]] const rkpk_file_functions& files() const noexcept { return files_; }

    // Loads the file at `path` from the last source that has it. The caller
    // gives the memory back with release(), when the file is not empty.
    [[nodiscard]] std::expected<LoadedFile, Error> load(std::string_view path) const noexcept;
    void release(const LoadedFile& file) const noexcept;

  private:
    // Load the file at `path`, which passed check_path() and has no start path.
    // They give Error::not_found when the file is not there. `later_sources` are
    // the sources that the search tried before `source`.
    [[nodiscard]] std::expected<LoadedFile, Error>
    load_from_source(const Source& source, std::span<const Source> later_sources,
                     std::string_view path) const noexcept;
    [[nodiscard]] std::expected<LoadedFile, Error>
    load_loose_file(std::string_view folder, std::string_view path) const noexcept;
    [[nodiscard]] std::expected<LoadedFile, Error>
    load_from_pack(const Source& source, std::string_view path) const noexcept;

    HostAllocator allocator_;
    rkpk_file_functions files_;
    // After the file functions, which close its packs.
    SourceList sources_;
};

} // namespace rakit::pack
