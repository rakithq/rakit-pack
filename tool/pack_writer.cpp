#include "pack_writer.hpp"

#include "core/little_endian.hpp"
#include "core/pack_format.hpp"
#include "core/xxh64.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <expected>
#include <span>
#include <string_view>
#include <system_error>
#include <vector>

namespace rakit::pack::tool {
namespace {

using HeaderBytes = std::array<unsigned char, format::header::size>;
using EntryBytes = std::array<unsigned char, format::entry::size>;

template <class T>
void write_little_endian(std::span<unsigned char> bytes, std::size_t position, T value) noexcept {
    const T stored = little_endian(value);
    std::memcpy(bytes.subspan(position, sizeof(stored)).data(), &stored, sizeof(stored));
}

} // namespace

std::expected<void, std::error_code> PackWriter::append(std::span<const unsigned char> bytes) {
    if (bytes.empty()) {
        return {};
    }
    if (const std::expected<void, std::error_code> written = output_->append(bytes); !written) {
        return written;
    }
    size_ += bytes.size();
    return {};
}

std::expected<void, std::error_code> PackWriter::align() {
    static_assert(format::header::size == format::alignment);
    constexpr std::array<unsigned char, format::alignment> zeros{};
    if (size_ == 0) {
        // The place of the header.
        return append(zeros);
    }
    const std::uint64_t rest = size_ % format::alignment;
    return rest == 0 ? std::expected<void, std::error_code>()
                     : append(std::span(zeros).first(zeros.size() - rest));
}

std::expected<void, std::error_code> PackWriter::add(std::string_view path,
                                                     std::span<const unsigned char> bytes) {
    if (const std::expected<void, std::error_code> aligned = align(); !aligned) {
        return aligned;
    }
    // A pack has room for 4 GiB of paths and for paths of 64 KiB. After that,
    // the casts give wrong numbers, and the reader refuses the pack.
    namespace field = format::entry;
    EntryBytes entry{};
    write_little_endian<std::uint64_t>(entry, field::position, size_);
    write_little_endian<std::uint64_t>(entry, field::packed_size, bytes.size());
    write_little_endian<std::uint64_t>(entry, field::full_size, bytes.size());
    write_little_endian<std::uint64_t>(entry, field::checksum, xxh64(bytes));
    write_little_endian(entry, field::path_position, static_cast<std::uint32_t>(paths_.size()));
    write_little_endian(entry, field::path_length, static_cast<std::uint16_t>(path.size()));
    write_little_endian(entry, field::compression, format::no_compression);
    entries_.insert(entries_.end(), entry.begin(), entry.end());
    paths_ += path;
    ++file_count_;
    return append(bytes);
}

std::expected<void, std::error_code> PackWriter::finish() {
    if (const std::expected<void, std::error_code> aligned = align(); !aligned) {
        return aligned;
    }
    const std::uint64_t list_position = size_;
    std::vector<unsigned char> list = entries_;
    list.insert(list.end(), paths_.begin(), paths_.end());
    if (const std::expected<void, std::error_code> written = append(list); !written) {
        return written;
    }
    namespace field = format::header;
    HeaderBytes header{};
    std::ranges::copy(format::mark, header.begin());
    write_little_endian(header, field::version, format::version);
    write_little_endian<std::uint64_t>(header, field::list_position, list_position);
    write_little_endian<std::uint64_t>(header, field::list_size, list.size());
    write_little_endian(header, field::file_count, file_count_);
    write_little_endian<std::uint64_t>(header, field::list_checksum, xxh64(list));
    write_little_endian<std::uint64_t>(header, field::checksum,
                                       xxh64(std::span(header).first<field::checksum>()));
    return output_->replace_start(header);
}

} // namespace rakit::pack::tool
