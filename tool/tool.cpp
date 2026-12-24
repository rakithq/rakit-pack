#include "tool.hpp"

#include "make_command.hpp"

#include <cstddef>
#include <span>
#include <string>

namespace rakit::pack::tool {

ToolResult run_tool(std::span<const std::string> arguments) {
    constexpr std::size_t make_argument_count = 3;
    if (arguments.size() == make_argument_count && arguments[0] == "make") {
        return make_pack(arguments[1], arguments[2]);
    }
    return {
        .exit_code = exit_wrong_command_line,
        .output = {},
        .problems = "usage: rakit-pack make <folder> <pack>\n",
    };
}

} // namespace rakit::pack::tool
