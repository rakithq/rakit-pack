#include "capi/capi.hpp"
#include "core/context.hpp"
#include "core/error.hpp"
#include "rakit_pack.h"

#include <cstddef>
#include <cstdint>
#include <expected>
#include <span>
#include <string_view>

namespace {

using rakit::pack::Error;
using rakit::pack::LoadedFile;
using rakit::pack::capi::from_handle;
using rakit::pack::capi::to_result;

} // namespace

extern "C" rkpk_result rkpk_file_load(rkpk_context* context, const char* path,
                                      std::size_t path_length, const void** out_data,
                                      std::size_t* out_size) {
    if (out_data != nullptr) {
        *out_data = nullptr;
    }
    if (out_size != nullptr) {
        *out_size = 0;
    }
    if (context == nullptr || out_data == nullptr || out_size == nullptr ||
        (path == nullptr && path_length > 0)) {
        return RKPK_ERROR_INVALID_ARGUMENT;
    }
    const std::expected<LoadedFile, Error> file =
        from_handle(context)->load(std::string_view(path, path_length));
    if (!file) {
        return to_result(file.error());
    }
    *out_data = file->data;
    *out_size = file->size;
    return RKPK_OK;
}

extern "C" rkpk_result rkpk_file_release(rkpk_context* context, const void* data,
                                         std::size_t size) {
    if (context == nullptr || (data != nullptr && size == 0)) {
        return RKPK_ERROR_INVALID_ARGUMENT;
    }
    if (data != nullptr) {
        from_handle(context)->release(LoadedFile{.data = data, .size = size});
    }
    return RKPK_OK;
}

extern "C" rkpk_result rkpk_file_open(rkpk_context* context, const char* path,
                                      std::size_t path_length, rkpk_file* out_file) {
    if (out_file == nullptr) {
        return RKPK_ERROR_INVALID_ARGUMENT;
    }
    *out_file = 0;
    if (context == nullptr || (path == nullptr && path_length > 0)) {
        return RKPK_ERROR_INVALID_ARGUMENT;
    }
    const std::expected<rkpk_file, Error> file =
        from_handle(context)->open(std::string_view(path, path_length));
    if (!file) {
        return to_result(file.error());
    }
    *out_file = *file;
    return RKPK_OK;
}

extern "C" rkpk_result rkpk_file_get_size(rkpk_context* context, rkpk_file file,
                                          std::uint64_t* out_size) {
    if (out_size == nullptr) {
        return RKPK_ERROR_INVALID_ARGUMENT;
    }
    *out_size = 0;
    if (context == nullptr) {
        return RKPK_ERROR_INVALID_ARGUMENT;
    }
    const std::expected<std::uint64_t, Error> size = from_handle(context)->file_size(file);
    if (!size) {
        return to_result(size.error());
    }
    *out_size = *size;
    return RKPK_OK;
}

extern "C" rkpk_result rkpk_file_read(rkpk_context* context, rkpk_file file, std::uint64_t position,
                                      void* buffer, std::size_t size, std::size_t* out_size) {
    if (out_size == nullptr) {
        return RKPK_ERROR_INVALID_ARGUMENT;
    }
    *out_size = 0;
    if (context == nullptr || (buffer == nullptr && size > 0)) {
        return RKPK_ERROR_INVALID_ARGUMENT;
    }
    const std::expected<std::size_t, Error> count = from_handle(context)->read(
        file, position, std::span(static_cast<unsigned char*>(buffer), size));
    if (!count) {
        return to_result(count.error());
    }
    *out_size = *count;
    return RKPK_OK;
}

extern "C" rkpk_result rkpk_file_close(rkpk_context* context, rkpk_file file) {
    if (context == nullptr) {
        return RKPK_ERROR_INVALID_ARGUMENT;
    }
    const std::expected<void, Error> closed = from_handle(context)->close(file);
    return closed ? RKPK_OK : to_result(closed.error());
}

extern "C" rkpk_result rkpk_file_list(rkpk_context* context, const char* path,
                                      std::size_t path_length, rkpk_list_callback callback,
                                      void* user_data) {
    if (context == nullptr || callback == nullptr || (path == nullptr && path_length > 0)) {
        return RKPK_ERROR_INVALID_ARGUMENT;
    }
    const std::expected<void, Error> listed =
        from_handle(context)->list(std::string_view(path, path_length), callback, user_data);
    return listed ? RKPK_OK : to_result(listed.error());
}
