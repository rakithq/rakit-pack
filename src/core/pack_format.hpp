#pragma once

#include <cstddef>
#include <cstdint>
#include <string_view>

// The numbers of the pack format, version 1. docs/pack-format.md is the owner
// and explains them.
namespace rakit::pack::format {

inline constexpr std::string_view mark = "RKPK";
inline constexpr std::uint32_t version = 1;
// Each file and the file list start at a multiple of this position.
inline constexpr std::uint64_t alignment = 64;
inline constexpr std::uint16_t no_compression = 0;

// The positions of the fields in the header.
namespace header {
inline constexpr std::size_t version = 4;
inline constexpr std::size_t list_position = 8;
inline constexpr std::size_t list_size = 16;
inline constexpr std::size_t file_count = 24;
inline constexpr std::size_t reserved_1 = 28;
inline constexpr std::size_t list_checksum = 32;
inline constexpr std::size_t reserved_2 = 40;
inline constexpr std::size_t reserved_3 = 48;
// The checksum of all header bytes before it.
inline constexpr std::size_t checksum = 56;
inline constexpr std::size_t size = 64;
} // namespace header

// The positions of the fields in an entry of the file list.
namespace entry {
inline constexpr std::size_t position = 0;
inline constexpr std::size_t packed_size = 8;
inline constexpr std::size_t full_size = 16;
inline constexpr std::size_t checksum = 24;
inline constexpr std::size_t path_position = 32;
inline constexpr std::size_t path_length = 36;
inline constexpr std::size_t compression = 38;
inline constexpr std::size_t reserved = 40;
inline constexpr std::size_t size = 48;
} // namespace entry

} // namespace rakit::pack::format
