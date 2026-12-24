#pragma once

#include "rakit_pack.h"

#include <string_view>

namespace rakit::pack::desktop {

// The list function of rkpk_file_functions for the operating system: gives each
// file below the folder at `place` to `callback`. The memory comes from the C
// heap, and the function has none when it returns.
[[nodiscard]] rkpk_result walk_folder(std::string_view place, rkpk_list_callback callback,
                                      void* callback_data) noexcept;

} // namespace rakit::pack::desktop
