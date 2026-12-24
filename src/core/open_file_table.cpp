#include "core/open_file_table.hpp"

#include "core/error.hpp"
#include "core/found_file.hpp"
#include "rakit_pack.h"

#include <algorithm>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <span>
#include <utility>

namespace rakit::pack {

// A handle has two numbers. The low bits are the number of the slot, from 1, so
// a handle is never 0. All other bits are the generation: how often the slot had
// a file. The slot number takes only as many bits as the table needs, so that
// the generation gets the most: 57 bits for a table of 64 slots.
//
// After the last generation, the numbers of a slot start again at 0, and a very
// old handle could then name a new file. With 64 slots and a million opens in
// each second, that is after more than 4,000 years. With the largest table, the
// generation still has 32 bits.

OpenFileTable::~OpenFileTable() {
    allocator_.destroy_array(slots_, RKPK_MEMORY_TAG_CONTEXT);
}

std::expected<void, Error> OpenFileTable::make_slots(std::uint32_t count) noexcept {
    const std::expected<std::span<Slot>, Error> slots =
        allocator_.create_array<Slot>(count, RKPK_MEMORY_TAG_CONTEXT);
    if (!slots) {
        return std::unexpected(slots.error());
    }
    slots_ = *slots;
    rkpk_file number = 0;
    for (Slot& slot : slots_) {
        slot.last_handle = ++number;
    }
    return {};
}

std::expected<rkpk_file, Error> OpenFileTable::add(FoundFile&& file) noexcept {
    if (!count_file()) {
        return std::unexpected(Error::too_many_open_files);
    }
    Slot& slot = claim_slot();
    slot.file = std::move(file);
    // The next generation. An overflow starts again at 0 and keeps the low bits.
    slot.last_handle += rkpk_file{1} << slot_number_bits();
    const rkpk_file handle = slot.last_handle;
    slot.handle.store(handle, std::memory_order_release);
    return handle;
}

bool OpenFileTable::count_file() noexcept {
    std::uint32_t count = file_count_.load(std::memory_order_relaxed);
    while (count < slots_.size()) {
        // A failed exchange gives the new count.
        if (file_count_.compare_exchange_weak(count, count + 1, std::memory_order_acquire,
                                              std::memory_order_relaxed)) {
            return true;
        }
    }
    return false;
}

OpenFileTable::Slot& OpenFileTable::claim_slot() noexcept {
    // This is not a wait for another thread: a second round comes only when
    // other threads closed files and opened new ones during the first one.
    while (true) {
        for (Slot& slot : slots_) {
            // The first look costs less than a claim that fails.
            if (!slot.is_used.load(std::memory_order_relaxed) &&
                !slot.is_used.exchange(true, std::memory_order_acquire)) {
                return slot;
            }
        }
    }
}

OpenFileTable::Slot* OpenFileTable::find_slot(rkpk_file handle) const noexcept {
    const rkpk_file number = handle & ((rkpk_file{1} << slot_number_bits()) - 1);
    if (number == 0 || number > slots_.size()) {
        return nullptr;
    }
    Slot& slot = slots_[static_cast<std::size_t>(number - 1)];
    return slot.handle.load(std::memory_order_acquire) == handle ? &slot : nullptr;
}

std::expected<const FoundFile*, Error> OpenFileTable::find(rkpk_file handle) const noexcept {
    const Slot* slot = find_slot(handle);
    if (slot == nullptr) {
        return std::unexpected(Error::invalid_handle);
    }
    return &slot->file;
}

std::expected<void, Error> OpenFileTable::close(rkpk_file handle) noexcept {
    Slot* slot = find_slot(handle);
    // Another thread can close the same handle after the look at the slot.
    if (slot == nullptr || !slot->handle.compare_exchange_strong(
                               handle, 0, std::memory_order_acquire, std::memory_order_relaxed)) {
        return std::unexpected(Error::invalid_handle);
    }
    // This closes a loose file. Only then can the slot get a new one.
    slot->file = FoundFile{};
    slot->is_used.store(false, std::memory_order_release);
    // After the slot is free, so that the count never promises a slot too early.
    file_count_.fetch_sub(1, std::memory_order_release);
    return {};
}

bool OpenFileTable::has_files() const noexcept {
    return file_count_.load(std::memory_order_acquire) > 0;
}

bool OpenFileTable::has_files_of(rkpk_source source) const noexcept {
    return std::ranges::any_of(slots_, [source](const Slot& slot) noexcept {
        return slot.handle.load(std::memory_order_acquire) != 0 && slot.file.source == source;
    });
}

} // namespace rakit::pack
