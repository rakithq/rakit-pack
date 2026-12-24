// The desktop file functions for the tests, and a look at the files that the
// program has open.
#pragma once

#include "rakit_pack.h"
#include "rakit_pack_desktop.h"
#include "rakit_test.hpp"

#include <cstddef>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#else
#include <unistd.h>
#endif

namespace rakit::test {

inline rkpk_file_functions desktop_functions() {
    rkpk_file_functions functions{};
    functions.struct_size = sizeof(functions);
    CHECK(rkpk_desktop_files_get_functions(&functions) == RKPK_OK);
    return functions;
}

// A number that grows with each file that this program has open.
inline std::size_t open_file_level() {
#ifdef _WIN32
    DWORD count = 0;
    CHECK(GetProcessHandleCount(GetCurrentProcess(), &count) != 0);
    return count;
#else
    // The system gives the lowest number that is free.
    const int lowest = dup(STDERR_FILENO);
    CHECK(lowest >= 0);
    close(lowest);
    return static_cast<std::size_t>(lowest);
#endif
}

} // namespace rakit::test
