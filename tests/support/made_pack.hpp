// Small packs in memory, for tests that need more than the stored pack.
#pragma once

#include "core/xxh64.hpp"
#include "editable_pack.hpp"

#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <span>
#include <string>
#include <string_view>
#include <utility>

namespace rakit::test {

// A file for make_pack(): its path and its text.
using PackedText = std::pair<std::string_view, std::string_view>;

// The bytes of a pack with `files`, which must be in the byte order of their
// paths. The positions are literals from docs/pack-format.md, as in
// EditablePack.
inline std::string make_pack(std::initializer_list<PackedText> files) {
    constexpr std::size_t header_size = 64;
    constexpr std::size_t entry_size = 48;
    const auto align = [](std::string& bytes) { bytes.resize((bytes.size() + 63) / 64 * 64); };

    EditablePack pack(std::string(header_size, '\0'));
    std::string entries(files.size() * entry_size, '\0');
    EditablePack list(std::move(entries));
    std::string paths;
    std::size_t entry = 0;
    for (const auto& [path, text] : files) {
        align(pack.bytes);
        const std::span bytes(reinterpret_cast<const unsigned char*>(text.data()), text.size());
        list.set<std::uint64_t>(entry, pack.bytes.size());
        list.set<std::uint64_t>(entry + 8, text.size());
        list.set<std::uint64_t>(entry + 16, text.size());
        list.set<std::uint64_t>(entry + 24, pack::xxh64(bytes));
        list.set<std::uint32_t>(entry + 32, static_cast<std::uint32_t>(paths.size()));
        list.set<std::uint16_t>(entry + 36, static_cast<std::uint16_t>(path.size()));
        pack.bytes += text;
        paths += path;
        entry += entry_size;
    }
    align(pack.bytes);
    pack.bytes.replace(0, 4, "RKPK");
    pack.set<std::uint32_t>(4, 1);
    pack.set<std::uint64_t>(8, pack.bytes.size());
    pack.set<std::uint64_t>(16, list.bytes.size() + paths.size());
    pack.set<std::uint32_t>(24, static_cast<std::uint32_t>(files.size()));
    pack.bytes += list.bytes;
    pack.bytes += paths;
    pack.seal();
    return pack.bytes;
}

} // namespace rakit::test
