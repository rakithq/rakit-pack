#pragma once

#include "core/host_file.hpp"
#include "core/pack.hpp"
#include "rakit_pack.h"

#include <cstdint>

namespace rakit::pack {

// A file that a search found, ready for reads: a part of an open pack, or a
// loose file, which closes when the object goes.
struct FoundFile {
    // The source that has the file. A handle and not a pointer, because the
    // sources move when the host adds one.
    rkpk_source source = 0;
    // The pack with the file, which does not move. Null for a loose file.
    const Pack* pack = nullptr;
    // Empty for a file in a pack.
    HostFile loose_file;
    // Where the bytes are in the pack. A loose file starts at 0.
    std::uint64_t position = 0;
    std::uint64_t size = 0;
    // The checksum from the file list, when a load must compare it.
    std::uint64_t checksum = 0;
    bool has_checksum = false;

    // The open file that has the bytes.
    [[nodiscard]] const HostFile& host_file() const noexcept {
        return pack != nullptr ? pack->file : loose_file;
    }
};

} // namespace rakit::pack
