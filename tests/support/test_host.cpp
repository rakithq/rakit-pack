#include "test_host.hpp"

#include "rakit_pack.h"

#include <algorithm>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <numeric>
#include <ranges>
#include <string>
#include <string_view>
#include <thread>
#include <utility>

namespace rakit::test {
namespace {

// The data directly in front of each block, so that a release can be checked
// with no other memory. A block can start at an odd address, so the header is
// copied as bytes.
struct BlockHeader {
    std::uint64_t magic;
    void* base;
    std::size_t size;
    std::size_t alignment;
    rkpk_memory_tag tag;
};

constexpr std::uint64_t live_magic = 0x52414b49544c4956U; // "RAKITLIV"

} // namespace

rkpk_allocator CountingAllocator::interface() noexcept {
    return rkpk_allocator{
        .user_data = this,
        .allocate = &CountingAllocator::allocate,
        .deallocate = &CountingAllocator::deallocate,
    };
}

std::size_t CountingAllocator::live_allocations() const noexcept {
    return std::accumulate(
        live_by_tag_.begin(), live_by_tag_.end(), std::size_t{0},
        [](std::size_t sum, const auto& live) { return sum + live.load(relaxed); });
}

std::size_t CountingAllocator::live_allocations(rkpk_memory_tag tag) const noexcept {
    return tag < live_by_tag_.size() ? live_by_tag_[tag].load(relaxed) : 0;
}

void* CountingAllocator::allocate(void* user_data, std::size_t size, std::size_t alignment,
                                  rkpk_memory_tag tag) noexcept {
    auto* self = static_cast<CountingAllocator*>(user_data);
    if (alignment == 0 || (alignment & (alignment - 1)) != 0 || tag >= self->live_by_tag_.size()) {
        self->errors_.fetch_add(1, relaxed);
        return nullptr;
    }
    if (self->fail_enabled_) {
        if (self->allocations_before_failure_ == 0) {
            return nullptr;
        }
        --self->allocations_before_failure_;
    }
    // Room for the header, for the step to an address with the alignment and
    // not twice the alignment, and for the misaligned byte.
    void* base = std::malloc(size + sizeof(BlockHeader) + (alignment * 3) + 1);
    if (base == nullptr) {
        return nullptr;
    }
    const std::uintptr_t twice = std::uintptr_t{alignment} * 2;
    const std::uintptr_t first = reinterpret_cast<std::uintptr_t>(base) + sizeof(BlockHeader);
    std::uintptr_t start = ((first + twice - 1) / twice * twice) + alignment;
    if (self->misaligned_) {
        ++start;
    }
    auto* memory = reinterpret_cast<unsigned char*>(start);
    const BlockHeader header{
        .magic = live_magic,
        .base = base,
        .size = size,
        .alignment = alignment,
        .tag = tag,
    };
    std::memcpy(memory - sizeof(header), &header, sizeof(header));
    // A pattern, so that a read of memory that the library did not write gives
    // a visible value and not zero.
    std::memset(memory, 0xCD, size);
    self->live_by_tag_[tag].fetch_add(1, relaxed);
    self->total_allocations_.fetch_add(1, relaxed);
    self->last_size_.store(size, relaxed);
    return memory;
}

void CountingAllocator::deallocate(void* user_data, void* memory, std::size_t size,
                                   std::size_t alignment, rkpk_memory_tag tag) noexcept {
    auto* self = static_cast<CountingAllocator*>(user_data);
    BlockHeader header{};
    unsigned char* header_bytes = static_cast<unsigned char*>(memory) - sizeof(header);
    std::memcpy(&header, header_bytes, sizeof(header));
    if (header.magic != live_magic || header.size != size || header.alignment != alignment ||
        header.tag != tag) {
        self->errors_.fetch_add(1, relaxed);
        return;
    }
    std::memset(header_bytes, 0, sizeof(header));
    self->live_by_tag_[tag].fetch_sub(1, relaxed);
    std::free(header.base);
}

void MemoryFiles::add(std::string place, std::string text) {
    auto file = std::make_unique<File>();
    file->text = std::move(text);
    file->size = file->text.size();
    files_.insert_or_assign(std::move(place), std::move(file));
}

void MemoryFiles::remove(std::string_view place) {
    files_.erase(files_.find(place));
}

void MemoryFiles::fail_open(std::string place, rkpk_result result) {
    std::unique_ptr<File>& file = files_[std::move(place)];
    if (file == nullptr) {
        file = std::make_unique<File>();
    }
    file->open_result = result;
}

void MemoryFiles::fail_read(std::string place, rkpk_result result) {
    std::unique_ptr<File>& file = files_[std::move(place)];
    if (file == nullptr) {
        file = std::make_unique<File>();
    }
    file->read_result = result;
}

void MemoryFiles::fail_list(std::string place, rkpk_result result) {
    list_results_.insert_or_assign(std::move(place), result);
}

void MemoryFiles::cut(std::string_view place, std::size_t size) {
    files_.find(place)->second->text.resize(size);
}

void MemoryFiles::grow(std::string_view place, std::string_view text) {
    files_.find(place)->second->text += text;
}

rkpk_file_functions MemoryFiles::interface() noexcept {
    return rkpk_file_functions{
        .struct_size = sizeof(rkpk_file_functions),
        .user_data = this,
        .open = &MemoryFiles::open,
        .read = &MemoryFiles::read,
        .close = &MemoryFiles::close,
        .list = &MemoryFiles::list,
    };
}

rkpk_result MemoryFiles::open(void* user_data, const char* place, std::size_t place_length,
                              void** out_file, std::uint64_t* out_size) noexcept {
    auto* self = static_cast<MemoryFiles*>(user_data);
    const std::string_view name(place, place_length);
    self->open_calls_.fetch_add(1, std::memory_order_relaxed);
    if (std::this_thread::get_id() == self->owner_) {
        self->last_place_ = name;
    }
    const auto found = self->files_.find(name);
    if (found == self->files_.end()) {
        return RKPK_ERROR_NOT_FOUND;
    }
    File& file = *found->second;
    if (file.open_result != RKPK_OK) {
        return file.open_result;
    }
    *out_file = &file;
    *out_size = file.size;
    file.open_count.fetch_add(1, std::memory_order_relaxed);
    return RKPK_OK;
}

rkpk_result MemoryFiles::read(void* /*user_data*/, void* file, std::uint64_t position, void* buffer,
                              std::size_t size, std::size_t* out_size) noexcept {
    const File& from = *static_cast<const File*>(file);
    if (from.read_result != RKPK_OK) {
        return from.read_result;
    }
    const std::size_t first = std::min<std::uint64_t>(position, from.text.size());
    const std::size_t count = std::min(size, from.text.size() - first);
    std::memcpy(buffer, from.text.data() + first, count);
    *out_size = count;
    return RKPK_OK;
}

void MemoryFiles::close(void* /*user_data*/, void* file) noexcept {
    // Null is no open file, so all files stay open then.
    if (file != nullptr) {
        static_cast<File*>(file)->open_count.fetch_sub(1, std::memory_order_relaxed);
    }
}

rkpk_result MemoryFiles::list(void* user_data, const char* place, std::size_t place_length,
                              rkpk_list_callback callback, void* callback_data) noexcept {
    auto* self = static_cast<MemoryFiles*>(user_data);
    std::string folder(place, place_length);
    self->list_calls_.fetch_add(1, std::memory_order_relaxed);
    const auto failure = self->list_results_.find(folder);
    if (!folder.empty() && !folder.ends_with('/') && !folder.ends_with('\\')) {
        folder += '/';
    }
    rkpk_result result = RKPK_ERROR_NOT_FOUND;
    // From the last file to the first one, because a host has no order.
    for (const auto& file : std::views::reverse(self->files_)) {
        const std::string_view name = file.first;
        if (name.starts_with(folder)) {
            result = RKPK_OK;
            const std::string_view path = name.substr(folder.size());
            if (callback(callback_data, path.data(), path.size()) != RKPK_LIST_CONTINUE) {
                return RKPK_OK;
            }
        }
    }
    return failure != self->list_results_.end() ? failure->second : result;
}

std::size_t MemoryFiles::open_files() const noexcept {
    return std::accumulate(
        files_.begin(), files_.end(), std::size_t{0}, [](std::size_t sum, const auto& entry) {
            return sum + entry.second->open_count.load(std::memory_order_relaxed);
        });
}

rkpk_source TestHost::add_folder(std::string_view place,
                                 std::string_view start_path) const noexcept {
    return add_source(RKPK_SOURCE_KIND_FOLDER, place, 0, start_path);
}

rkpk_source TestHost::add_pack(std::string_view place, rkpk_source_flags flags,
                               std::string_view start_path) const noexcept {
    return add_source(RKPK_SOURCE_KIND_PACK, place, flags, start_path);
}

rkpk_source TestHost::add_source(rkpk_source_kind kind, std::string_view place,
                                 rkpk_source_flags flags,
                                 std::string_view start_path) const noexcept {
    rkpk_source_desc source{};
    source.struct_size = sizeof(source);
    source.kind = kind;
    source.place = place.data();
    source.place_length = place.size();
    source.flags = flags;
    source.start_path = start_path.data();
    source.start_path_length = start_path.size();
    rkpk_source handle = 0;
    rkpk_source_add(context, &source, &handle);
    return handle;
}

Loaded TestHost::load(std::string_view path) const {
    const void* data = nullptr;
    std::size_t size = 0;
    Loaded loaded;
    loaded.result = rkpk_file_load(context, path.data(), path.size(), &data, &size);
    if (data != nullptr) {
        loaded.text.assign(static_cast<const char*>(data), size);
    }
    rkpk_file_release(context, data, size);
    return loaded;
}

rkpk_file TestHost::open(std::string_view path) const noexcept {
    rkpk_file file = 0;
    rkpk_file_open(context, path.data(), path.size(), &file);
    return file;
}

Loaded TestHost::read(rkpk_file file, std::uint64_t position, std::size_t size) const {
    // One more byte than the library may write, so that a write after the end
    // shows.
    constexpr char guard = '#';
    Loaded part;
    std::string buffer(size + 1, guard);
    std::size_t count = 0;
    part.result = rkpk_file_read(context, file, position, buffer.data(), size, &count);
    part.text = buffer.back() == guard ? buffer.substr(0, count) : "<write after the buffer>";
    return part;
}

Listed TestHost::list(std::string_view path) const {
    Listed listed;
    listed.result = rkpk_file_list(
        context, path.data(), path.size(),
        [](void* user_data, const char* file, std::size_t length) -> rkpk_list_action {
            static_cast<Listed*>(user_data)->paths.emplace_back(file, length);
            return RKPK_LIST_CONTINUE;
        },
        &listed);
    return listed;
}

} // namespace rakit::test
