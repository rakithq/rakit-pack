// Rakit Pack has no build options yet. A library with options sets its
// RKPK_BUILD_OPTION_* bits here from them.
#include "rkpk_build_options.h" // IWYU pragma: keep

#include "rakit_pack.h"

#include <cstdint>

extern "C" std::uint32_t rkpk_get_build_options(void) {
    return 0;
}
