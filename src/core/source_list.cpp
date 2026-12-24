#include "core/source_list.hpp"

#include "core/error.hpp"
#include "core/host_file.hpp"
#include "core/pack.hpp"
#include "core/pack_list.hpp"
#include "rakit_pack.h"

#include <algorithm>
#include <cstddef>
#include <expected>
#include <span>
#include <string_view>
#include <utility>

namespace rakit::pack {

SourceList::~SourceList() {
    for (const Source& source : sources_.span()) {
        release(source);
    }
}

std::expected<rkpk_source, Error> SourceList::add_folder(std::string_view place,
                                                         rkpk_source_flags flags) noexcept {
    return add(place, nullptr, flags);
}

std::expected<rkpk_source, Error> SourceList::add_pack(std::string_view place,
                                                       rkpk_source_flags flags,
                                                       const rkpk_file_functions& files) noexcept {
    std::expected<HostFile, Error> file = HostFile::open(files, place);
    if (!file) {
        return std::unexpected(file.error());
    }
    std::expected<PackList, Error> list = PackList::read(allocator_, *file);
    if (!list) {
        return std::unexpected(list.error());
    }
    const std::expected<Pack*, Error> pack =
        allocator_.create<Pack>(RKPK_MEMORY_TAG_SOURCE, std::move(*file), std::move(*list));
    if (!pack) {
        return std::unexpected(pack.error());
    }
    const std::expected<rkpk_source, Error> source = add(place, *pack, flags);
    if (!source) {
        allocator_.destroy(*pack, RKPK_MEMORY_TAG_SOURCE);
    }
    return source;
}

std::expected<rkpk_source, Error> SourceList::add(std::string_view place, Pack* pack,
                                                  rkpk_source_flags flags) noexcept {
    const std::expected<char*, Error> copy =
        allocator_.allocate_array<char>(place.size(), RKPK_MEMORY_TAG_SOURCE);
    if (!copy) {
        return std::unexpected(copy.error());
    }
    std::ranges::copy(place, *copy);
    const rkpk_source handle = last_handle_ + 1;
    const std::expected<void, Error> added = sources_.push_back(Source{
        .handle = handle,
        .place = *copy,
        .place_length = place.size(),
        .pack = pack,
        .flags = flags,
    });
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
            release(source);
            return {};
        }
    }
    return std::unexpected(Error::invalid_handle);
}

void SourceList::release(const Source& source) const noexcept {
    allocator_.deallocate_array(source.place, source.place_length, RKPK_MEMORY_TAG_SOURCE);
    if (source.pack != nullptr) {
        allocator_.destroy(source.pack, RKPK_MEMORY_TAG_SOURCE);
    }
}

} // namespace rakit::pack
