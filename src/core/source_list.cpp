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

std::string_view Source::loose_folder() const noexcept {
    if (pack == nullptr) {
        return place();
    }
    const std::size_t separator = place().find_last_of("/\\");
    if (separator == std::string_view::npos) {
        return {};
    }
    // The text before the separator is empty for the root folder too, but the
    // working folder is another folder.
    return separator == 0 ? "/" : place().substr(0, separator);
}

SourceList::~SourceList() {
    for (const Source& source : sources_.span()) {
        release(source);
    }
}

std::expected<rkpk_source, Error> SourceList::add_folder(const SourceSettings& settings) noexcept {
    return add(settings, nullptr);
}

std::expected<rkpk_source, Error> SourceList::add_pack(const SourceSettings& settings,
                                                       const rkpk_file_functions& files) noexcept {
    std::expected<HostFile, Error> file = HostFile::open(files, settings.place);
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
    const std::expected<rkpk_source, Error> source = add(settings, *pack);
    if (!source) {
        allocator_.destroy(*pack, RKPK_MEMORY_TAG_SOURCE);
    }
    return source;
}

std::expected<rkpk_source, Error> SourceList::add(const SourceSettings& settings,
                                                  Pack* pack) noexcept {
    const std::size_t text_size = settings.place.size() + settings.start_path.size();
    const std::expected<char*, Error> text =
        allocator_.allocate_array<char>(text_size, RKPK_MEMORY_TAG_SOURCE);
    if (!text) {
        return std::unexpected(text.error());
    }
    std::ranges::copy(settings.place, *text);
    std::ranges::copy(settings.start_path, *text + settings.place.size());
    const rkpk_source handle = last_handle_ + 1;
    const std::expected<void, Error> added = sources_.push_back(Source{
        .handle = handle,
        .text = *text,
        .place_length = settings.place.size(),
        .start_path_length = settings.start_path.size(),
        .pack = pack,
        .flags = settings.flags,
    });
    if (!added) {
        allocator_.deallocate_array(*text, text_size, RKPK_MEMORY_TAG_SOURCE);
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
    allocator_.deallocate_array(source.text, source.place_length + source.start_path_length,
                                RKPK_MEMORY_TAG_SOURCE);
    if (source.pack != nullptr) {
        allocator_.destroy(source.pack, RKPK_MEMORY_TAG_SOURCE);
    }
}

} // namespace rakit::pack
