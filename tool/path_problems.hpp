#pragma once

#include <span>
#include <string>
#include <vector>

namespace rakit::pack::tool {

// What is wrong with a file, a folder or a pack.
struct Problem {
    // The path of the file or the folder in the pack, or a name from the command
    // line.
    std::string path;
    std::string reason;

    [[nodiscard]] bool operator==(const Problem&) const noexcept = default;
};

// The text for the error output: one line for each problem, and then `last`.
[[nodiscard]] std::string problem_text(std::span<const Problem> problems, const std::string& last);

// Finds all paths that do not work on each system: paths that break the path
// rules, names that Windows cannot use, two paths that differ only in
// uppercase and lowercase ASCII letters, and a file that is also a folder.
// `paths` are the files of a folder or of a pack in byte order, with no "/" at
// the start. The problems of a folder
// name come one time, not again for each file in it. They are in no order.
[[nodiscard]] std::vector<Problem> find_path_problems(std::span<const std::string> paths);

} // namespace rakit::pack::tool
