#include "desktop/system_result.hpp"

#include "desktop/native_path.hpp"
#include "rakit_pack.h"

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#else
#include <cerrno>
#endif

namespace rakit::pack::desktop {

rkpk_result last_error_result() noexcept {
#ifdef _WIN32
    switch (GetLastError()) {
    case ERROR_FILE_NOT_FOUND:
    case ERROR_PATH_NOT_FOUND:
    // A file is in the place of a folder.
    case ERROR_DIRECTORY:
    // Windows cannot have a file with this name, so it is not there.
    case ERROR_INVALID_NAME:
    case ERROR_BAD_PATHNAME:
    case ERROR_FILENAME_EXCED_RANGE:
    // The server or its shared folder is not there.
    case ERROR_BAD_NETPATH:
    case ERROR_BAD_NET_NAME:
        return RKPK_ERROR_NOT_FOUND;
    case ERROR_NOT_ENOUGH_MEMORY:
    case ERROR_OUTOFMEMORY:
        return RKPK_ERROR_OUT_OF_MEMORY;
    default:
        return RKPK_ERROR_FILE_READ;
    }
#else
    switch (errno) {
    case ENOENT:
    // A file is in the place of a folder.
    case ENOTDIR:
    // The system cannot have a file with this name, so it is not there. EINVAL
    // and EILSEQ come from file systems that refuse some characters.
    case ENAMETOOLONG:
    case EINVAL:
    case EILSEQ:
        return RKPK_ERROR_NOT_FOUND;
    case ENOMEM:
        return RKPK_ERROR_OUT_OF_MEMORY;
    default:
        return RKPK_ERROR_FILE_READ;
    }
#endif
}

rkpk_result name_error_result(const NativePath& name) noexcept {
    return name.error() == FileError::out_of_memory ? RKPK_ERROR_OUT_OF_MEMORY
                                                    : RKPK_ERROR_FILE_READ;
}

} // namespace rakit::pack::desktop
