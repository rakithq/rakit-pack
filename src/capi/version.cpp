#include "rakit_pack.h"

#include <cstdint>

extern "C" std::uint32_t rkpk_get_version(void) {
    return RKPK_VERSION;
}
