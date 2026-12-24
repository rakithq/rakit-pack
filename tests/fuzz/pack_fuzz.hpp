// The fuzz check of the library: the bytes of one pack in, all functions that
// read a pack run, and the results checked. The fuzz test and the libFuzzer
// program use it.
#pragma once

#include <string>
#include <string_view>

namespace rakit::test {

// Opens and lists `bytes` as a pack, and loads its files and reads them in parts,
// three times:
//   - as they are,
//   - with right checksums, so that a change of the header or of the file list
//     gets to the checks behind them,
//   - with right sizes and checksums, so that a pack with more or fewer bytes
//     does too.
// Gives false when a result breaks a rule, for example a file outside the pack
// or memory that the library keeps. The sanitizers find a memory fault.
[[nodiscard]] bool check_pack_bytes(std::string_view bytes);

// The bytes with right checksums of the files, of the file list and of the
// header, as far as these are inside the bytes. With `repair_size`, the file
// list also ends at the end of the bytes, and each file has two equal sizes.
[[nodiscard]] std::string repair_pack(std::string_view bytes, bool repair_size);

} // namespace rakit::test
