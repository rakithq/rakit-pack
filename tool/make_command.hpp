#pragma once

#include "core/error.hpp"
#include "tool.hpp"

#include <expected>
#include <filesystem>
#include <span>
#include <string>

namespace rakit::pack::tool {

// The command `make`: makes the pack `pack` with all files of `folder`. The
// names are UTF-8. A pack with that name stays as it is until the new pack is
// complete and passed the checks of the reader.
[[nodiscard]] ToolResult make_pack(const std::string& folder, const std::string& pack);

// Reads the pack at `place` as a game does, and loads all of `files` from it.
// Gives the first error.
[[nodiscard]] std::expected<void, Error> check_pack(const std::filesystem::path& place,
                                                    std::span<const std::string> files);

} // namespace rakit::pack::tool
