#pragma once

#include "core/error.hpp"

#include <expected>
#include <string_view>

namespace rakit::pack {

// Checks a path against the path rules of rkpk_file_load(). Gives the path
// with no "/" at its start, or Error::invalid_path.
[[nodiscard]] std::expected<std::string_view, Error> check_path(std::string_view path) noexcept;

// Checks the path of a folder: a start path, or the path of rkpk_file_list(). It
// follows the path rules, but it can also have a "/" at its end, and it can be
// empty. Gives it with no "/" at its start and its end, or Error::invalid_path.
[[nodiscard]] std::expected<std::string_view, Error>
check_folder_path(std::string_view path) noexcept;

// Takes the start path of a source and the "/" after it off a path. Both texts
// passed their checks. Gives Error::not_found when the path is not below the
// start path, so that the source cannot have the file.
[[nodiscard]] std::expected<std::string_view, Error>
remove_start_path(std::string_view path, std::string_view start_path) noexcept;

// The files of one source that are below a path.
struct SourcePart {
    // The folder in the source that has them. It is empty for all files of the
    // source.
    std::string_view folder;
    // The path of this folder for the game. It can be empty too.
    std::string_view path;
};

// Finds the part of a source with `start_path` that is below `path`. Both texts
// passed check_folder_path(). Gives Error::not_found when the source has no file
// there.
[[nodiscard]] std::expected<SourcePart, Error>
find_source_part(std::string_view path, std::string_view start_path) noexcept;

} // namespace rakit::pack
