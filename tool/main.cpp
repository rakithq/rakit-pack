#include "tool.hpp"

#include <cstddef>
#include <cstdio>
#include <span>
#include <string>
#include <vector>

#ifdef _WIN32
#include "core/utf8.hpp"
#include "text.hpp"

#include <algorithm>
#include <string_view>

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#endif

namespace {

using rakit::pack::tool::run_tool;
using rakit::pack::tool::ToolResult;

int run(std::span<const std::string> arguments) {
    const ToolResult result = run_tool(arguments);
    // When the output is closed, there is no place to show that.
    static_cast<void>(std::fputs(result.output.c_str(), stdout));
    // A build log has both outputs in one file. Keep them in their order there.
    static_cast<void>(std::fflush(stdout));
    static_cast<void>(std::fputs(result.problems.c_str(), stderr));
    return result.exit_code;
}

} // namespace

#ifdef _WIN32

// Windows gives the arguments of main() in an old character set that does not
// have all letters. Here they are UTF-16.
int wmain(int argc, wchar_t** argv) {
    std::vector<std::string> arguments;
    for (int index = 1; index < argc; ++index) {
        const std::wstring_view argument(argv[index]);
        arguments.push_back(
            rakit::pack::tool::utf8_from_utf16(std::u16string(argument.begin(), argument.end())));
    }
    if (!std::ranges::all_of(arguments, rakit::pack::is_valid_utf8)) {
        static_cast<void>(std::fputs("rakit-pack: a name is not valid UTF-16\n", stderr));
        return rakit::pack::tool::exit_wrong_command_line;
    }
    // The console has one character set for all of its programs, so the old one
    // comes back at the end.
    const UINT old_character_set = GetConsoleOutputCP();
    SetConsoleOutputCP(CP_UTF8);
    const int exit_code = run(arguments);
    SetConsoleOutputCP(old_character_set);
    return exit_code;
}

#else

int main(int argc, char** argv) {
    const std::span<char*> all(argv, static_cast<std::size_t>(argc));
    // A program can start this one with no arguments at all, not even a name.
    const std::vector<std::string> arguments(all.begin() + (all.empty() ? 0 : 1), all.end());
    return run(arguments);
}

#endif
