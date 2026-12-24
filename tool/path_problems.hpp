#pragma once

#include <span>
#include <string>
#include <vector>

namespace rakit::pack::tool {

// Why a file or a folder cannot go into a pack.
struct Problem {
    // The path of the file or the folder below the folder of the files.
    std::string path;
    std::string reason;

    [[nodiscard]] bool operator==(const Problem&) const noexcept = default;
};

// Finds all paths that do not work on each system: paths that break the path
// rules, names that Windows cannot use, and two paths that differ only in
// uppercase and lowercase ASCII letters. `paths` are the files of a folder in
// byte order, with no "/" at the start. A folder with a bad name gives one
// problem, not one for each file in it. The problems are in no order.
[[nodiscard]] std::vector<Problem> find_path_problems(std::span<const std::string> paths);

} // namespace rakit::pack::tool
