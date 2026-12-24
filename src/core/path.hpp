#pragma once

#include "core/error.hpp"

#include <expected>
#include <string_view>

namespace rakit::pack {

// Checks a path against the path rules of rkpk_file_load(). Gives the path
// with no "/" at its start, or Error::invalid_path.
[[nodiscard]] std::expected<std::string_view, Error> check_path(std::string_view path) noexcept;

// Checks a start path against the rules of rkpk_source_desc. Gives it with no
// "/" at its start and its end, so it can be empty, or Error::invalid_path.
[[nodiscard]] std::expected<std::string_view, Error>
check_start_path(std::string_view start_path) noexcept;

// Takes the start path of a source and the "/" after it off a path. Both texts
// passed their checks. Gives Error::not_found when the path is not below the
// start path, so that the source cannot have the file.
[[nodiscard]] std::expected<std::string_view, Error>
remove_start_path(std::string_view path, std::string_view start_path) noexcept;

} // namespace rakit::pack
