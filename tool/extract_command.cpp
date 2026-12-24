#include "extract_command.hpp"

#include "core/error.hpp"
#include "core/pack_list.hpp"
#include "pack_file.hpp"
#include "path_problems.hpp"
#include "temporary_file.hpp"
#include "text.hpp"
#include "tool.hpp"

#include <algorithm>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

namespace rakit::pack::tool {
namespace {

ToolResult failure(std::span<const Problem> problems, const std::string& last) {
    return {.exit_code = exit_problem, .output = {}, .problems = problem_text(problems, last)};
}

// The problems of all paths of the pack. The library reads each path that
// stays below its source, but Windows does more with some names: it opens a
// device for "nul", and it removes a dot at the end.
std::vector<Problem> path_problems(const PackList& list) {
    std::vector<std::string> paths;
    paths.reserve(list.file_count());
    for (std::uint32_t index = 0; index < list.file_count(); ++index) {
        paths.emplace_back(list.file(index).path);
    }
    std::vector<Problem> problems = find_path_problems(paths);
    std::ranges::stable_sort(problems, {}, &Problem::path);
    return problems;
}

// Makes the folder if it is not there. Gives the reason when the files cannot
// go into it.
std::optional<std::string> prepare_folder(const std::filesystem::path& folder) {
    std::error_code error;
    std::filesystem::create_directories(folder, error);
    // An empty name gives no error on each system, and then no folder is there.
    if (!error && !std::filesystem::is_directory(folder, error) && !error) {
        error = std::make_error_code(std::errc::not_a_directory);
    }
    const bool is_empty = !error && std::filesystem::is_empty(folder, error);
    if (error) {
        return "cannot use the folder: " + error.message();
    }
    if (!is_empty) {
        return "the folder is not empty";
    }
    return std::nullopt;
}

// Writes one file of the pack to `path`. Gives the reason when it cannot, and
// leaves no file then: a damaged file must not look like a good one.
std::optional<std::string> extract_file(PackFile& pack, const PackedFile& packed,
                                        const std::filesystem::path& path) {
    const auto write_problem = [](const std::error_code& error) {
        return "cannot write the file: " + error.message();
    };
    std::error_code error;
    std::filesystem::create_directories(path.parent_path(), error);
    if (error) {
        return write_problem(error);
    }
    // This never replaces a file, also when the system takes two paths of the
    // pack for one: Windows compares more than the ASCII letters.
    std::expected<TemporaryFile, std::error_code> file = TemporaryFile::create_at(path);
    if (!file) {
        return write_problem(file.error());
    }
    std::expected<void, std::error_code> written;
    const std::expected<void, Error> read =
        pack.read_file(packed, [&](std::span<const unsigned char> part) {
            written = file->append(part);
            return written.has_value();
        });
    if (!read) {
        return std::string(error_text(read.error()));
    }
    if (written) {
        written = file->keep();
    }
    if (!written) {
        return write_problem(written.error());
    }
    return std::nullopt;
}

} // namespace

ToolResult extract_pack(const std::string& pack, const std::string& folder) {
    const std::string nothing = "no file was extracted";
    std::expected<PackFile, std::string> file = open_pack(pack);
    if (!file) {
        const Problem problem{.path = pack, .reason = file.error()};
        return failure({&problem, 1}, nothing);
    }
    const PackList& list = file->list();
    // All paths before the first write, so that a refused pack changes nothing.
    if (const std::vector<Problem> problems = path_problems(list); !problems.empty()) {
        return failure(problems, nothing);
    }
    const std::filesystem::path place = to_path(folder);
    if (const std::optional<std::string> reason = prepare_folder(place)) {
        const Problem problem{.path = folder, .reason = *reason};
        return failure({&problem, 1}, nothing);
    }
    const std::string count = file_count_text(list.file_count());
    std::vector<Problem> problems;
    std::uint64_t sum = 0;
    for (std::uint32_t index = 0; index < list.file_count(); ++index) {
        const PackedFile packed = list.file(index);
        // A damaged file does not stop the others: they can be all that is left.
        if (std::optional<std::string> reason =
                extract_file(*file, packed, place / to_path(packed.path))) {
            problems.push_back({.path = std::string(packed.path), .reason = std::move(*reason)});
        }
        sum += packed.size;
    }
    if (!problems.empty()) {
        return failure(problems,
                       std::to_string(problems.size()) + " of " + count + " were not extracted");
    }
    return {
        .exit_code = exit_success,
        .output = printable(folder) + ": " + count + ", " + std::to_string(sum) + " bytes\n",
        .problems = {},
    };
}

} // namespace rakit::pack::tool
