#include "rakit_pack.h"
#include "rakit_test.hpp"

#include <cstdint>

TEST_CASE("library reports the version of its header") {
    CHECK(rkpk_get_version() == RKPK_VERSION);
}

TEST_CASE("version packs major, minor and patch into 10, 10 and 12 bits") {
    CHECK(RKPK_MAKE_VERSION(3, 25, 1027) == 0x00C19403U);
    CHECK(RKPK_MAKE_VERSION(1, 0, 0) == 0x00400000U);
    CHECK(RKPK_MAKE_VERSION(0, 1, 0) == 0x00001000U);
    CHECK(RKPK_MAKE_VERSION(0, 0, 1) == 0x00000001U);
    CHECK(RKPK_MAKE_VERSION(1023, 1023, 4095) == 0xFFFFFFFFU);
}

TEST_CASE("version unpacks major, minor and patch") {
    const std::uint32_t version = RKPK_MAKE_VERSION(3, 25, 1027);
    CHECK(RKPK_VERSION_GET_MAJOR(version) == 3);
    CHECK(RKPK_VERSION_GET_MINOR(version) == 25);
    CHECK(RKPK_VERSION_GET_PATCH(version) == 1027);
    CHECK(RKPK_VERSION_GET_MAJOR(0xFFFFFFFFU) == 1023);
    CHECK(RKPK_VERSION_GET_MINOR(0xFFFFFFFFU) == 1023);
    CHECK(RKPK_VERSION_GET_PATCH(0xFFFFFFFFU) == 4095);
}
