#pragma once

#include "tool.hpp"

#include <string>

namespace rakit::pack::tool {

// The command `list`: shows the files of the pack `pack` with their sizes, and
// the sum. The name is UTF-8.
[[nodiscard]] ToolResult list_pack(const std::string& pack);

} // namespace rakit::pack::tool
