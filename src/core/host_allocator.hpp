#pragma once

#include "core/error.hpp"
#include "rakit_pack.h"

#include <cstddef>
#include <cstdint>
#include <expected>
#include <limits>
#include <new> // IWYU pragma: keep (placement new in create())
#include <span>
#include <type_traits>
#include <utility>

namespace rakit::pack {

// The memory source of a context: the allocator that the host gave. All
// memory of the library comes from here.
class HostAllocator {
  public:
    explicit HostAllocator(const rkpk_allocator& allocator) noexcept : allocator_(allocator) {}

    // Makes a T in memory from this allocator. Gives the errors of
    // allocate_block().
    template <class T, class... Args>
    [[nodiscard]] std::expected<T*, Error> create(rkpk_memory_tag tag,
                                                  Args&&... args) const noexcept {
        const std::expected<void*, Error> memory = allocate_block(sizeof(T), alignof(T), tag);
        if (!memory) {
            return std::unexpected(memory.error());
        }
        return ::new (*memory) T(std::forward<Args>(args)...);
    }

    // Destroys a T from create() and releases its memory. Takes a copy of
    // this allocator first, so that T can own the allocator it came from.
    template <class T> void destroy(T* object, rkpk_memory_tag tag) const noexcept {
        const HostAllocator self = *this;
        object->~T();
        self.deallocate_block(object, sizeof(T), alignof(T), tag);
    }

    // Gets memory for `count` objects of T, with no objects made in it. T must
    // be trivial, so that the memory can be used as an array of T at once.
    // Gives the errors of allocate_block().
    template <class T>
    [[nodiscard]] std::expected<T*, Error> allocate_array(std::size_t count,
                                                          rkpk_memory_tag tag) const noexcept {
        static_assert(std::is_trivially_copyable_v<T> && std::is_trivially_destructible_v<T>);
        if (count > std::numeric_limits<std::size_t>::max() / sizeof(T)) {
            return std::unexpected(Error::out_of_memory);
        }
        const std::expected<void*, Error> memory =
            allocate_block(count * sizeof(T), alignof(T), tag);
        if (!memory) {
            return std::unexpected(memory.error());
        }
        return static_cast<T*>(*memory);
    }

    // Releases memory from allocate_array() with the same count and tag.
    template <class T>
    void deallocate_array(T* memory, std::size_t count, rkpk_memory_tag tag) const noexcept {
        deallocate_block(static_cast<void*>(memory), count * sizeof(T), alignof(T), tag);
    }

    // Makes `count` objects of T in one block, each with its default value.
    // Gives the errors of allocate_block().
    template <class T>
    [[nodiscard]] std::expected<std::span<T>, Error>
    create_array(std::size_t count, rkpk_memory_tag tag) const noexcept {
        // The size must not wrap around: with 32 bits, a small block would then
        // take the place of a large one.
        if (count > std::numeric_limits<std::size_t>::max() / sizeof(T)) {
            return std::unexpected(Error::out_of_memory);
        }
        const std::expected<void*, Error> memory =
            allocate_block(count * sizeof(T), alignof(T), tag);
        if (!memory) {
            return std::unexpected(memory.error());
        }
        T* first = static_cast<T*>(*memory);
        for (std::size_t index = 0; index < count; ++index) {
            ::new (static_cast<void*>(first + index)) T();
        }
        return std::span(first, count);
    }

    // Destroys the objects from create_array() and releases their memory. An
    // empty array has none.
    template <class T>
    void destroy_array(std::span<T> objects, rkpk_memory_tag tag) const noexcept {
        if (objects.empty()) {
            return;
        }
        for (T& object : objects) {
            object.~T();
        }
        deallocate_block(objects.data(), objects.size_bytes(), alignof(T), tag);
    }

    // A block of `size` bytes with `alignment`, a power of two. Gives
    // Error::out_of_memory when the host has no memory, and
    // Error::invalid_argument when the host gives a block without the
    // alignment: an object there is undefined behavior.
    [[nodiscard]] std::expected<void*, Error>
    allocate_block(std::size_t size, std::size_t alignment, rkpk_memory_tag tag) const noexcept {
        void* memory = allocator_.allocate(allocator_.user_data, size, alignment, tag);
        if (memory == nullptr) {
            return std::unexpected(Error::out_of_memory);
        }
        if (reinterpret_cast<std::uintptr_t>(memory) % alignment != 0) {
            deallocate_block(memory, size, alignment, tag);
            return std::unexpected(Error::invalid_argument);
        }
        return memory;
    }

    // Releases a block from allocate_block() with the same size, alignment
    // and tag.
    void deallocate_block(void* memory, std::size_t size, std::size_t alignment,
                          rkpk_memory_tag tag) const noexcept {
        allocator_.deallocate(allocator_.user_data, memory, size, alignment, tag);
    }

  private:
    rkpk_allocator allocator_;
};

} // namespace rakit::pack
