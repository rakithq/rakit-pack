#pragma once

#include <span>
#include <string>

namespace rakit::pack::tool {

// The values are a promise to build scripts.
inline constexpr int exit_success = 0;
inline constexpr int exit_problem = 1;
inline constexpr int exit_wrong_command_line = 2;

// What a run of the tool gives: its exit code, and the text (UTF-8) for the
// normal output and for the error output.
struct ToolResult {
    int exit_code = exit_success;
    std::string output;
    std::string problems;
};

// Runs rakit-pack. `arguments` are UTF-8, with no program name.
[[nodiscard]] ToolResult run_tool(std::span<const std::string> arguments);

} // namespace rakit::pack::tool
