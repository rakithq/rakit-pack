#include "core/context.hpp"

#include "core/error.hpp"
#include "core/host_allocator.hpp"
#include "core/host_file.hpp"
#include "core/path.hpp"
#include "core/source_list.hpp"
#include "rakit_pack.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <expected>
#include <limits>
#include <span>
#include <string_view>

namespace rakit::pack {
namespace {

// The place of a file: the place of its source, a "/" and its path. It is on
// the stack, so that a search makes no allocation.
class FilePlace {
  public:
    // `path` passed check_path(), and the place of a source has its own limit,
    // so the text always fits.
    FilePlace(const Source& source, std::string_view path) noexcept {
        const std::string_view folder(source.place, source.place_length);
        append(folder);
        // On Linux, a "\" at the end is a part of the name. A folder with such
        // a name is so rare that all systems have the same rule.
        if (!folder.ends_with('/') && !folder.ends_with('\\')) {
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

std::expected<LoadedFile, Error> load_all(const HostAllocator& allocator,
                                          const HostFile& file) noexcept {
    if (file.size() == 0) {
        return LoadedFile{};
    }
    // A program with 32 bits has no memory for such a file.
    if (file.size() > std::numeric_limits<std::size_t>::max()) {
        return std::unexpected(Error::out_of_memory);
    }
    const auto size = static_cast<std::size_t>(file.size());
    const std::expected<void*, Error> memory =
        allocator.allocate_block(size, RKPK_FILE_ALIGNMENT, RKPK_MEMORY_TAG_FILE);
    if (!memory) {
        return std::unexpected(memory.error());
    }
    const std::expected<void, Error> read =
        file.read_all(0, std::span(static_cast<unsigned char*>(*memory), size));
    if (!read) {
        allocator.deallocate_block(*memory, size, RKPK_FILE_ALIGNMENT, RKPK_MEMORY_TAG_FILE);
        return std::unexpected(read.error());
    }
    return LoadedFile{.data = *memory, .size = size};
}

} // namespace

std::expected<Context*, Error> Context::create(const HostAllocator& allocator,
                                               const rkpk_file_functions& files) noexcept {
    return allocator.create<Context>(RKPK_MEMORY_TAG_CONTEXT, allocator, files);
}

void Context::destroy(Context* context) noexcept {
    context->allocator_.destroy(context, RKPK_MEMORY_TAG_CONTEXT);
}

std::expected<LoadedFile, Error> Context::load(std::string_view path) const noexcept {
    const std::expected<std::string_view, Error> checked = check_path(path);
    if (!checked) {
        return std::unexpected(checked.error());
    }
    const std::span<const Source> sources = sources_.span();
    for (std::size_t index = sources.size(); index > 0; --index) {
        const FilePlace place(sources[index - 1], *checked);
        const std::expected<HostFile, Error> file = HostFile::open(files_, place.view());
        if (file) {
            return load_all(allocator_, *file);
        }
        // Any other error stops the search: the game must see that the file of
        // the later source has a problem, not get an older file.
        if (file.error() != Error::not_found) {
            return std::unexpected(file.error());
        }
    }
    return std::unexpected(Error::not_found);
}

void Context::release(const LoadedFile& file) const noexcept {
    // The memory came from the host allocator in load_all(): it is not const.
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-const-cast): the C API gives the bytes as const.
    allocator_.deallocate_block(const_cast<void*>(file.data), file.size, RKPK_FILE_ALIGNMENT,
                                RKPK_MEMORY_TAG_FILE);
}

} // namespace rakit::pack
