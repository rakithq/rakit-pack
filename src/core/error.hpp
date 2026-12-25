#pragma once

#include <cstdint>

namespace rakit::pack {

// The cause of a failure in a core function. Each value has one error result
// code in the C API (see to_result in src/capi/capi.hpp).
enum class Error : std::uint8_t {
    invalid_argument,
    invalid_struct_size,
    version_mismatch,
    out_of_memory,
    invalid_path,
    not_found,
    file_read,
    invalid_handle,
    invalid_pack,
    unsupported_pack,
    checksum,
    too_many_open_files,
    busy,
};

} // namespace rakit::pack
