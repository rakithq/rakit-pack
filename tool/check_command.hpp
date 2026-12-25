#pragma once

#include "tool.hpp"

#include <string>

namespace rakit::pack::tool {

// The command `check`: reads all bytes of the pack `pack`, and shows all
// damaged files and all places with wrong bytes between them. The name is
// UTF-8.
[[nodiscard]] ToolResult check_all(const std::string& pack);

} // namespace rakit::pack::tool
