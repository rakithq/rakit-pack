// The stored packs of tests/packs and the files that they hold.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <ios>
#include <string>
#include <string_view>

namespace rakit::test {

// Reads all bytes of a file. A file that is not there gives no bytes. The
// string takes no stream iterators: GCC 14 warns about a null pointer in them.
inline std::string read_file(const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::binary);
    std::string bytes;
    std::array<char, 4096> part{};
    while (file) {
        file.read(part.data(), part.size());
        bytes.append(part.data(), static_cast<std::size_t>(file.gcount()));
    }
    return bytes;
}

// Reads all bytes of a file in tests/packs. The name is UTF-8. A file that is
// not there gives no bytes.
inline std::string read_packs_file(std::string_view name) {
    const std::filesystem::path folder(RAKIT_TEST_PACKS_DIR);
    return read_file(folder / std::u8string(name.begin(), name.end()));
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
