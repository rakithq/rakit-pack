#include "core/source_list.hpp"

#include "core/error.hpp"
#include "rakit_pack.h"

#include <algorithm>
#include <cstddef>
#include <expected>
#include <span>
#include <string_view>

namespace rakit::pack {

SourceList::~SourceList() {
    for (const Source& source : sources_.span()) {
        allocator_.deallocate_array(source.place, source.place_length, RKPK_MEMORY_TAG_SOURCE);
    }
}

std::expected<rkpk_source, Error> SourceList::add_folder(std::string_view place) noexcept {
    const std::expected<char*, Error> copy =
        allocator_.allocate_array<char>(place.size(), RKPK_MEMORY_TAG_SOURCE);
    if (!copy) {
        return std::unexpected(copy.error());
    }
    std::ranges::copy(place, *copy);
    const rkpk_source handle = last_handle_ + 1;
    const std::expected<void, Error> added =
        sources_.push_back(Source{.handle = handle, .place = *copy, .place_length = place.size()});
    if (!added) {
        allocator_.deallocate_array(*copy, place.size(), RKPK_MEMORY_TAG_SOURCE);
        return std::unexpected(added.error());
    }
    last_handle_ = handle;
    return handle;
}

std::expected<void, Error> SourceList::remove(rkpk_source handle) noexcept {
    const std::span<const Source> sources = sources_.span();
    for (std::size_t index = 0; index < sources.size(); ++index) {
        const Source source = sources[index];
        if (source.handle == handle) {
            sources_.remove_at(index);
            allocator_.deallocate_array(source.place, source.place_length, RKPK_MEMORY_TAG_SOURCE);
            return {};
        }
    }
    return std::unexpected(Error::invalid_handle);
}

} // namespace rakit::pack
