#include "pack_file.hpp"

#include "core/error.hpp"
#include "core/host_allocator.hpp"
#include "core/host_file.hpp"
#include "core/pack_list.hpp"
#include "rakit_pack.h"
#include "rakit_pack_desktop.h"
#include "text.hpp"

#include <cstddef>
#include <expected>
#include <filesystem>
#include <new>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>

namespace rakit::pack::tool {
namespace {

// Large enough that the number of reads does not matter.
constexpr std::size_t buffer_size = std::size_t{256} * 1024;

void* allocate(void* /*user_data*/, std::size_t size, std::size_t alignment,
               rkpk_memory_tag /*tag*/) noexcept {
    return ::operator new(size, std::align_val_t(alignment), std::nothrow);
}

void deallocate(void* /*user_data*/, void* memory, std::size_t /*size*/, std::size_t alignment,
                rkpk_memory_tag /*tag*/) noexcept {
    ::operator delete(memory, std::align_val_t(alignment));
}

} // namespace

HostAllocator heap_allocator() noexcept {
    return HostAllocator({.user_data = nullptr, .allocate = &allocate, .deallocate = &deallocate});
}

const rkpk_file_functions& desktop_files() noexcept {
    static const rkpk_file_functions functions = [] {
        rkpk_file_functions files{};
        files.struct_size = sizeof(files);
        // The only failures are a null pointer and a wrong size.
        static_cast<void>(rkpk_desktop_files_get_functions(&files));
        return files;
    }();
    return functions;
}

std::string_view error_text(Error error) noexcept {
    switch (error) {
    case Error::out_of_memory:
        return "not enough memory";
    case Error::not_found:
        return "there is no such file";
    case Error::invalid_pack:
        return "not a pack, or a damaged pack";
    case Error::unsupported_pack:
        return "this rakit-pack does not know the format version or a compression of the pack";
    case Error::checksum:
        return "the checksum is wrong";
    default:
        return "cannot read the file";
    }
}

PackFile::PackFile(HostFile&& file, PackList&& list)
    : file_(std::move(file)), list_(std::move(list)), buffer_(buffer_size) {}

std::expected<PackFile, Error> PackFile::open(std::string_view place) {
    std::expected<HostFile, Error> file = HostFile::open(desktop_files(), place);
    if (!file) {
        return std::unexpected(file.error());
    }
    std::expected<PackList, Error> list = PackList::read(heap_allocator(), *file);
    if (!list) {
        return std::unexpected(list.error());
    }
    return PackFile(std::move(*file), std::move(*list));
}

std::expected<PackFile, std::string> open_pack(const std::string& place) {
    std::expected<PackFile, Error> pack = PackFile::open(place);
    if (pack) {
        return std::move(*pack);
    }
    // For the library, a folder is a file that is not there.
    std::error_code ignored;
    if (pack.error() == Error::not_found &&
        std::filesystem::is_directory(to_path(place), ignored)) {
        return std::unexpected("a folder, not a pack");
    }
    return std::unexpected(std::string(error_text(pack.error())));
}

} // namespace rakit::pack::tool
