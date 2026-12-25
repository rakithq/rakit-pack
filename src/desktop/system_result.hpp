#pragma once

#include "desktop/native_path.hpp"
#include "rakit_pack.h"

namespace rakit::pack::desktop {

// The result for the error of the last call to the operating system on this
// thread, for an open of a file or a folder. RKPK_ERROR_NOT_FOUND is the result
// also when the system cannot have a file with this name.
[[nodiscard]] rkpk_result last_error_result() noexcept;

// The result for a place whose native name is null.
[[nodiscard]] rkpk_result name_error_result(const NativePath& name) noexcept;

} // namespace rakit::pack::desktop
