// Shared parts of the C API layer.
#pragma once

#include "core/context.hpp"
#include "core/error.hpp"
#include "rakit_pack.h"

#include <cstddef>
#include <cstring>
#include <expected>
#include <utility>

namespace rakit::pack::capi {

// rkpk_context is an opaque name for the core Context.
inline rkpk_context* to_handle(Context* context) noexcept {
    return reinterpret_cast<rkpk_context*>(context);
}

inline Context* from_handle(rkpk_context* context) noexcept {
    return reinterpret_cast<Context*>(context);
}

// The result code of the C API for an error of the core. The switch has no
// default, so that the compiler warns when an Error value has no case.
inline rkpk_result to_result(Error error) noexcept {
    switch (error) {
    case Error::invalid_argument:
        return RKPK_ERROR_INVALID_ARGUMENT;
    case Error::invalid_struct_size:
        return RKPK_ERROR_INVALID_STRUCT_SIZE;
    case Error::version_mismatch:
        return RKPK_ERROR_VERSION_MISMATCH;
    case Error::out_of_memory:
        return RKPK_ERROR_OUT_OF_MEMORY;
    case Error::invalid_path:
        return RKPK_ERROR_INVALID_PATH;
    case Error::not_found:
        return RKPK_ERROR_NOT_FOUND;
    case Error::file_read:
        return RKPK_ERROR_FILE_READ;
    case Error::invalid_handle:
        return RKPK_ERROR_INVALID_HANDLE;
    case Error::invalid_pack:
        return RKPK_ERROR_INVALID_PACK;
    case Error::unsupported_pack:
        return RKPK_ERROR_UNSUPPORTED_PACK;
    case Error::checksum:
        return RKPK_ERROR_CHECKSUM;
    case Error::too_many_open_files:
        return RKPK_ERROR_TOO_MANY_OPEN_FILES;
    case Error::busy:
        return RKPK_ERROR_BUSY;
    }
    std::unreachable();
}

// Copies the fields of a host struct that its struct_size covers into a
// struct of the size that this library knows. Fields that the host does not
// know are zero. `first_size` is the size of the struct in its first release.
template <class Struct>
std::expected<Struct, Error> read_struct(const Struct& from_host, std::size_t first_size) noexcept {
    if (from_host.struct_size < first_size || from_host.struct_size > sizeof(Struct)) {
        return std::unexpected(Error::invalid_struct_size);
    }
    Struct out{};
    std::memcpy(&out, &from_host, from_host.struct_size);
    return out;
}

} // namespace rakit::pack::capi
