#include "core/context.hpp"

#include "capi/capi.hpp"
#include "core/error.hpp"
#include "core/host_allocator.hpp"
#include "rakit_pack.h"

#include <cstddef>
#include <cstdint>
#include <expected>

namespace {

using rakit::pack::Context;
using rakit::pack::Error;
using rakit::pack::HostAllocator;
using rakit::pack::capi::from_handle;
using rakit::pack::capi::read_struct;
using rakit::pack::capi::to_handle;
using rakit::pack::capi::to_result;

// The sizes of the structs in their first release.
constexpr std::size_t context_desc_first_size = sizeof(rkpk_context_desc);
constexpr std::size_t file_functions_first_size = sizeof(rkpk_file_functions);

// A host built with header version `host_version` can use this library when
// the major versions are equal and, before 1.0, the minor versions are equal
// too (docs/c-api-rules.md, rule 8).
bool is_compatible_version(std::uint32_t host_version) noexcept {
    static_assert(RKPK_VERSION_MAJOR == 0, "add the rule for version 1.0 and later");
    return RKPK_VERSION_GET_MAJOR(host_version) == RKPK_VERSION_MAJOR &&
           RKPK_VERSION_GET_MINOR(host_version) == RKPK_VERSION_MINOR;
}

// Checks a host description and makes a context from it.
std::expected<Context*, Error> create_context(const rkpk_context_desc* desc) noexcept {
    if (desc == nullptr) {
        return std::unexpected(Error::invalid_argument);
    }
    // struct_size and version come first in each version of the struct, so
    // read them before the size check: a newer host must get a version error.
    if (desc->struct_size < offsetof(rkpk_context_desc, version) + sizeof(desc->version)) {
        return std::unexpected(Error::invalid_struct_size);
    }
    if (!is_compatible_version(desc->version)) {
        return std::unexpected(Error::version_mismatch);
    }
    const std::expected<rkpk_context_desc, Error> settings =
        read_struct(*desc, context_desc_first_size);
    if (!settings) {
        return std::unexpected(settings.error());
    }
    if (settings->allocator.allocate == nullptr || settings->allocator.deallocate == nullptr ||
        settings->files == nullptr) {
        return std::unexpected(Error::invalid_argument);
    }
    const std::expected<rkpk_file_functions, Error> files =
        read_struct(*settings->files, file_functions_first_size);
    if (!files) {
        return std::unexpected(files.error());
    }
    if (files->open == nullptr || files->read == nullptr || files->close == nullptr ||
        files->list == nullptr) {
        return std::unexpected(Error::invalid_argument);
    }
    const std::uint32_t max_open_files =
        settings->max_open_files == 0 ? RKPK_DEFAULT_MAX_OPEN_FILES : settings->max_open_files;
    return Context::create(HostAllocator(settings->allocator), *files, settings->lookup,
                           max_open_files);
}

} // namespace

extern "C" rkpk_result rkpk_context_create(const rkpk_context_desc* desc,
                                           rkpk_context** out_context) {
    if (out_context == nullptr) {
        return RKPK_ERROR_INVALID_ARGUMENT;
    }
    *out_context = nullptr;
    const std::expected<Context*, Error> context = create_context(desc);
    if (!context) {
        return to_result(context.error());
    }
    *out_context = to_handle(*context);
    return RKPK_OK;
}

extern "C" rkpk_result rkpk_context_destroy(rkpk_context* context) {
    if (context == nullptr) {
        return RKPK_OK;
    }
    const std::expected<void, Error> destroyed = Context::destroy(from_handle(context));
    return destroyed ? RKPK_OK : to_result(destroyed.error());
}
