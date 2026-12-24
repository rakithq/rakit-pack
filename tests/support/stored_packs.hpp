// The stored packs of tests/packs and the files that they hold.
#pragma once

#include <array>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <ios>
#include <iterator>
#include <string>
#include <string_view>

namespace rakit::test {

// Reads all bytes of a file in tests/packs. The name is UTF-8. A file that is
// not there gives no bytes.
inline std::string read_packs_file(std::string_view name) {
    const std::filesystem::path folder(RAKIT_TEST_PACKS_DIR);
    std::ifstream file(folder / std::u8string(name.begin(), name.end()), std::ios::binary);
    return {std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
}

// A file of version-1.rkpk.
struct StoredFile {
    std::string_view path;
    std::uint64_t position;
    std::uint64_t size;
};

// The files of version-1.rkpk in the order of the format: the bytes of the
// paths. Uppercase comes before lowercase, and "-", "." and "/" have this
// order. The positions are multiples of 64, and an empty file takes no space.
inline constexpr auto version_1_files = std::to_array<StoredFile>({
    {.path = "B.txt", .position = 64, .size = 49},
    {.path = "a-b.txt", .position = 128, .size = 28},
    {.path = "a.txt", .position = 192, .size = 28},
    {.path = "a/b.txt", .position = 256, .size = 20},
    {.path = "empty.bin", .position = 320, .size = 0},
    {.path = "exactly-64.bin", .position = 320, .size = 64},
    {.path = "menü.txt", .position = 384, .size = 14},
    {.path = "sound/step.bin", .position = 448, .size = 200},
    {.path = "text/lines.txt", .position = 704, .size = 26},
});

} // namespace rakit::test
