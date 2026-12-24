#pragma once

#include "path_problems.hpp"

#include <filesystem>
#include <string>
#include <vector>

namespace rakit::pack::tool {

// What a pack of a folder has. The paths start at the folder and have "/"
// between the names.
struct FolderScan {
    // In byte order.
    std::vector<std::string> files;
    // The files and folders that a pack does not take, and why. In byte order.
    std::vector<Problem> ignored;
    // What the scan cannot read, and what is not a file or a folder. In no
    // order.
    std::vector<Problem> problems;
};

// Finds all files of `folder`. It ignores the file `pack`, which can be a pack
// that an earlier run put into the folder. When `pack` is another file of the
// folder, that is a problem.
[[nodiscard]] FolderScan scan_folder(const std::filesystem::path& folder,
                                     const std::filesystem::path& pack);

} // namespace rakit::pack::tool
