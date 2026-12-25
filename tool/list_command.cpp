#include "list_command.hpp"

#include "core/pack_list.hpp"
#include "pack_file.hpp"
#include "text.hpp"
#include "tool.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <string>

namespace rakit::pack::tool {

ToolResult list_pack(const std::string& pack) {
    const std::expected<PackFile, std::string> file = open_pack(pack);
    if (!file) {
        return {
            .exit_code = exit_problem,
            .output = {},
            .problems = "rakit-pack: " + printable(pack) + ": " + file.error() + "\n",
        };
    }
    const PackList& list = file->list();
    std::uint64_t sum = 0;
    std::uint64_t largest = 0;
    for (std::uint32_t index = 0; index < list.file_count(); ++index) {
        const std::uint64_t size = list.file(index).size;
        // The files are in the pack one after the other, so the sum is not
        // larger than the pack.
        sum += size;
        largest = std::max(largest, size);
    }
    // The size comes first, so that a sort of the lines finds the large files.
    const std::size_t width = std::to_string(largest).size();
    ToolResult result;
    for (std::uint32_t index = 0; index < list.file_count(); ++index) {
        const PackedFile packed = list.file(index);
        const std::string size = std::to_string(packed.size);
        result.output += std::string(width - size.size(), ' ') + size + "  ";
        result.output += printable(packed.path) + "\n";
    }
    result.output += printable(pack) + ": " + file_count_text(list.file_count()) + ", " +
                     std::to_string(sum) + " bytes (the pack has " + std::to_string(file->size()) +
                     " bytes)\n";
    return result;
}

} // namespace rakit::pack::tool
