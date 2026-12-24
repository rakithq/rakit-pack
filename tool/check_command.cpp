#include "check_command.hpp"

#include "core/error.hpp"
#include "core/pack_format.hpp"
#include "core/pack_list.hpp"
#include "pack_file.hpp"
#include "path_problems.hpp"
#include "text.hpp"
#include "tool.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <span>
#include <string>
#include <vector>

namespace rakit::pack::tool {
namespace {

// Finds the first byte that is not 0 from `position` to `end`, where no file
// is. The library does not look at these bytes, because they change no file.
void check_gap(PackFile& file, std::uint64_t position, std::uint64_t end, const std::string& pack,
               std::vector<Problem>& problems) {
    const std::expected<void, Error> read =
        file.read(position, end - position, [&](std::span<const unsigned char> part) {
            const auto wrong =
                std::ranges::find_if(part, [](unsigned char byte) { return byte != 0; });
            position += static_cast<std::uint64_t>(wrong - part.begin());
            if (wrong == part.end()) {
                return true;
            }
            problems.push_back({
                .path = pack,
                .reason =
                    "the byte at " + std::to_string(position) + " is in no file, but it is not 0",
            });
            return false;
        });
    if (!read) {
        problems.push_back({.path = pack, .reason = std::string(error_text(read.error()))});
    }
}

} // namespace

ToolResult check_all(const std::string& pack) {
    std::expected<PackFile, std::string> file = open_pack(pack);
    if (!file) {
        return {
            .exit_code = exit_problem,
            .output = {},
            .problems = "rakit-pack: " + printable(pack) + ": " + file.error() + "\n",
        };
    }
    const std::uint32_t count = file->list().file_count();
    std::vector<Problem> problems;
    std::size_t damaged = 0;
    std::uint64_t files_end = format::header::size;
    for (std::uint32_t index = 0; index < count; ++index) {
        const PackedFile packed = file->list().file(index);
        check_gap(*file, files_end, packed.position, pack, problems);
        if (const std::expected<void, Error> checked = file->check_file(packed); !checked) {
            problems.push_back({
                .path = std::string(packed.path),
                .reason = std::string(error_text(checked.error())),
            });
            ++damaged;
        }
        files_end = packed.position + packed.size;
    }
    check_gap(*file, files_end, file->list_position(), pack, problems);
    if (!problems.empty()) {
        return {
            .exit_code = exit_problem,
            .output = {},
            .problems = problem_text(problems, printable(pack) + ": the pack is damaged (" +
                                                   std::to_string(damaged) + " of " +
                                                   file_count_text(count) + ")"),
        };
    }
    return {
        .exit_code = exit_success,
        .output = printable(pack) + ": " + file_count_text(count) + ", no damage\n",
        .problems = {},
    };
}

} // namespace rakit::pack::tool
