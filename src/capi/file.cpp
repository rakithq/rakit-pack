#include "capi/capi.hpp"
#include "core/context.hpp"
#include "core/error.hpp"
#include "rakit_pack.h"

#include <cstddef>
#include <expected>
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
