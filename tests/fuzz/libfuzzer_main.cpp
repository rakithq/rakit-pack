// The libFuzzer program of the pack reader. Build it with
// -DRAKIT_PACK_BUILD_FUZZER=ON; CI runs it for a short time on the stored packs
// in tests/packs.
#include "pack_fuzz.hpp"

#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <string_view>

// libFuzzer calls the function by this name.
// NOLINTNEXTLINE(misc-use-internal-linkage,readability-identifier-naming): name of libFuzzer.
extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
    if (!rakit::test::check_pack_bytes(
            std::string_view(reinterpret_cast<const char*>(data), size))) {
        std::abort();
    }
    return 0;
}
