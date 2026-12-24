#pragma once

#include "tool.hpp"

#include <string>

namespace rakit::pack::tool {

// The command `extract`: writes the files of the pack `pack` into `folder`,
// which must be empty or not there. The names are UTF-8.
[[nodiscard]] ToolResult extract_pack(const std::string& pack, const std::string& folder);

} // namespace rakit::pack::tool
