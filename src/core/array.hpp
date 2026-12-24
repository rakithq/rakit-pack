#pragma once

#include "core/error.hpp"
#include "core/host_allocator.hpp"
#include "rakit_pack.h"

#include <algorithm>
#include <cstddef>
#include <expected>
#include <span>
#include <type_traits>

namespace rakit::pack {

// A growable array in memory from the host allocator. T must be trivial, so
// that the array can copy its items as bytes.
template <class T> class Array {
    static_assert(std::is_trivially_copyable_v<T> && std::is_trivially_destructible_v<T>);

  public:
    Array(const HostAllocator& allocator, rkpk_memory_tag tag) noexcept
        : allocator_(allocator), tag_(tag) {}
    ~Array() { release(); }
    Array(const Array&) = delete;
    Array& operator=(const Array&) = delete;
    Array(Array&&) = delete;
    Array& operator=(Array&&) = delete;

    // Adds an item at the end. On failure, the array does not change.
    [[nodiscard]] std::expected<void, Error> push_back(const T& item) noexcept {
        if (size_ == capacity_) {
            // `item` can be in this array, and the growth releases its memory.
            const T copy = item;
            if (const std::expected<void, Error> grown = grow(size_ + 1); !grown) {
                return grown;
            }
            items_[size_] = copy;
        } else {
            items_[size_] = item;
        }
        ++size_;
        return {};
    }

    // Adds a copy of `items`, which are not in this array, at the end. On
    // failure, the array does not change.
    [[nodiscard]] std::expected<void, Error> append(std::span<const T> items) noexcept {
        if (items.size() > capacity_ - size_) {
            if (const std::expected<void, Error> grown = grow(size_ + items.size()); !grown) {
                return grown;
            }
        }
        std::ranges::copy(items, items_ + size_);
        size_ += items.size();
        return {};
    }

    // Removes the item at `index`, which must be in the array. The other items
    // keep their order.
    void remove_at(std::size_t index) noexcept {
        std::copy(items_ + index + 1, items_ + size_, items_ + index);
        --size_;
    }

    [[nodiscard]] std::span<const T> span() const noexcept { return {items_, size_}; }
    [[nodiscard]] std::span<T> span() noexcept { return {items_, size_}; }

    // Keeps only the first `size` items. There are at least that many.
    void shrink(std::size_t size) noexcept { size_ = size; }

  private:
    // Makes room for `needed` items. It at least doubles the capacity, so that a
    // series of calls allocates only a few times.
    [[nodiscard]] std::expected<void, Error> grow(std::size_t needed) noexcept {
        constexpr std::size_t minimum_capacity = 8;
        const std::size_t capacity = std::max({needed, capacity_ * 2, minimum_capacity});
        const std::expected<T*, Error> items = allocator_.allocate_array<T>(capacity, tag_);
        if (!items) {
            return std::unexpected(items.error());
        }
        std::copy_n(items_, size_, *items);
        release();
        items_ = *items;
        capacity_ = capacity;
        return {};
    }

    void release() noexcept {
        if (items_ != nullptr) {
            allocator_.deallocate_array(items_, capacity_, tag_);
        }
    }

    HostAllocator allocator_;
    rkpk_memory_tag tag_;
    T* items_ = nullptr;
    std::size_t size_ = 0;
    std::size_t capacity_ = 0;
};

} // namespace rakit::pack
