#pragma once

#include "core/host_file.hpp"
#include "core/pack_list.hpp"

#include <utility>

namespace rakit::pack {

// An open pack of the source list. The pack closes when the object goes.
struct Pack {
    // Use HostFile::open() and PackList::read() first, so that a Pack always
    // passed its checks.
    Pack(HostFile&& open_file, PackList&& checked_list) noexcept
        : file(std::move(open_file)), list(std::move(checked_list)) {}

    HostFile file;
    PackList list;
};

} // namespace rakit::pack
