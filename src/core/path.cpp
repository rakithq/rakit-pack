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

std::expected<std::string_view, Error> check_folder_path(std::string_view path) noexcept {
    // First the length, with the two free slashes: with a wrong one from the
    // host, a look at the end of the text would be outside its memory.
    if (path.size() > std::size_t{RKPK_MAX_PATH_LENGTH} + 2) {
        return std::unexpected(Error::invalid_path);
    }
    if (path.empty() || path == "/") {
        return std::string_view();
    }
    if (path.ends_with('/')) {
        path.remove_suffix(1);
    }
    return check_path(path);
}

std::expected<std::string_view, Error> remove_start_path(std::string_view path,
                                                         std::string_view start_path) noexcept {
    if (start_path.empty()) {
        return path;
    }
    if (!path.starts_with(start_path)) {
        return std::unexpected(Error::not_found);
    }
    path.remove_prefix(start_path.size());
    // The start path can end inside a part: "player" and "player2/a.txt".
    if (!path.starts_with('/')) {
        return std::unexpected(Error::not_found);
    }
    // A path has no "/" at its end, so the rest is never empty.
    path.remove_prefix(1);
    return path;
}

std::expected<SourcePart, Error> find_source_part(std::string_view path,
                                                  std::string_view start_path) noexcept {
    // The path is the start path or a folder above it, so all files of the
    // source are below it.
    // NOLINTNEXTLINE(readability-suspicious-call-argument): the start path is below the path here.
    if (path == start_path || remove_start_path(start_path, path)) {
        return SourcePart{.folder = {}, .path = start_path};
    }
    const std::expected<std::string_view, Error> folder = remove_start_path(path, start_path);
    if (!folder) {
        return std::unexpected(folder.error());
    }
    return SourcePart{.folder = *folder, .path = path};
}

} // namespace rakit::pack
