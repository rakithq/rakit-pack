#include "tool.hpp"

#include "check_command.hpp"
#include "extract_command.hpp"
#include "list_command.hpp"
#include "make_command.hpp"

#include <cstddef>
#include <span>
#include <string>

namespace rakit::pack::tool {

ToolResult run_tool(std::span<const std::string> arguments) {
    const std::string command = arguments.empty() ? std::string() : arguments[0];
    constexpr std::size_t one_name = 2;
    constexpr std::size_t two_names = 3;
    if (arguments.size() == one_name && command == "list") {
        return list_pack(arguments[1]);
    }
    if (arguments.size() == one_name && command == "check") {
        return check_all(arguments[1]);
    }
    if (arguments.size() == two_names && command == "make") {
        return make_pack(arguments[1], arguments[2]);
    }
    if (arguments.size() == two_names && command == "extract") {
        return extract_pack(arguments[1], arguments[2]);
    }
    return {
        .exit_code = exit_wrong_command_line,
        .output = {},
        .problems = "usage: rakit-pack make <folder> <pack>\n"
                    "       rakit-pack list <pack>\n"
                    "       rakit-pack extract <pack> <folder>\n"
                    "       rakit-pack check <pack>\n",
    };
}

} // namespace rakit::pack::tool
