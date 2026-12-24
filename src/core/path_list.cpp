#include "core/path_list.hpp"

#include "core/error.hpp"
#include "core/path.hpp"

#include <algorithm>
#include <cstddef>
#include <expected>
#include <span>
#include <string_view>

namespace rakit::pack {

std::expected<void, Error> PathList::add(std::string_view folder, std::string_view path) noexcept {
    const std::size_t position = text_.span().size();
    const std::string_view start = folder.empty() ? "" : "/";
    for (const std::string_view part : {start, folder, std::string_view("/"), path}) {
        if (const std::expected<void, Error> added = text_.append(std::span<const char>(part));
            !added) {
            return added;
        }
    }
    const Entry entry{.position = position, .length = text_.span().size() - position};
    if (!check_path(text_of(entry))) {
        text_.shrink(position);
        return {};
    }
    return entries_.push_back(entry);
}

void PathList::sort() noexcept {
    const auto text = [this](const Entry& entry) noexcept { return text_of(entry); };
    const std::span<Entry> entries = entries_.span();
    // A string_view compares its characters as bytes with no sign, so UTF-8
    // text comes after ASCII text on all systems.
    std::ranges::sort(entries, {}, text);
    const auto repeated = std::ranges::unique(entries, {}, text);
    entries_.shrink(entries.size() - repeated.size());
}

} // namespace rakit::pack
