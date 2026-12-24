#include "core/path.hpp"

#include "core/error.hpp"
#include "core/utf8.hpp"
#include "rakit_pack.h"

#include <algorithm>
#include <cstddef>
#include <expected>
#include <string_view>

namespace rakit::pack {
namespace {

// A part of a path is the text between two "/". A "\" is a "/" on Windows,
// and a ":" there names a drive or a stream of a file. A zero byte ends a
// path too early in the functions of an operating system.
bool is_valid_part(std::string_view part) noexcept {
    constexpr std::string_view refused("\\:\0", 3);
    return !part.empty() && part != "." && part != ".." &&
           part.find_first_of(refused) == std::string_view::npos;
}

} // namespace

std::expected<std::string_view, Error> check_path(std::string_view path) noexcept {
    if (path.starts_with('/')) {
        path.remove_prefix(1);
    }
    if (path.size() > RKPK_MAX_PATH_LENGTH || !is_valid_utf8(path)) {
        return std::unexpected(Error::invalid_path);
    }
    // An empty path has one part, which is empty, so it fails too.
    std::size_t first = 0;
    while (first <= path.size()) {
        const std::size_t end = std::min(path.find('/', first), path.size());
        if (!is_valid_part(path.substr(first, end - first))) {
            return std::unexpected(Error::invalid_path);
        }
        first = end + 1;
    }
    return path;
}

} // namespace rakit::pack
