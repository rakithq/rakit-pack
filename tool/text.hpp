#pragma once

#include <cstddef>
#include <filesystem>
#include <string>
#include <string_view>

namespace rakit::pack::tool {

// The UTF-8 text of a UTF-16 text of Windows. Windows lets a name have half of
// a surrogate pair. Such a half gives 3 bytes that are not valid UTF-8, so
// that the path rules find it.
[[nodiscard]] std::string utf8_from_utf16(std::u16string_view text);

// The text of a path of the operating system. On Linux and macOS, a name can
// have any bytes, and they do not change here.
[[nodiscard]] std::string to_utf8(const std::filesystem::path& path);

// The path of the operating system for a text, which must be valid UTF-8 on
// Windows.
[[nodiscard]] std::filesystem::path to_path(std::string_view text);

// The text with "\xNN" for each byte that is a part of a control character or
// is not valid UTF-8, so that a file name cannot control the terminal.
[[nodiscard]] std::string printable(std::string_view text);

// "1 file", or "N files".
[[nodiscard]] std::string file_count_text(std::size_t count);

// The text with lowercase ASCII letters. Windows compares more letters, but
// its table for them depends on the disk.
[[nodiscard]] std::string ascii_lowercase(std::string_view text);

} // namespace rakit::pack::tool
