#pragma once

#include "core/error.hpp"

#include <expected>
#include <string_view>

namespace rakit::pack {

// Checks a path against the path rules of rkpk_file_load(). Gives the path
// with no "/" at its start, or Error::invalid_path.
[[nodiscard]] std::expected<std::string_view, Error> check_path(std::string_view path) noexcept;

} // namespace rakit::pack
