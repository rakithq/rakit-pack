#pragma once

#include "core/error.hpp"
#include "core/found_file.hpp"
#include "core/host_allocator.hpp"
#include "rakit_pack.h"

#include <atomic>
#include <bit>
#include <cstdint>
#include <expected>
#include <span>

namespace rakit::pack {

// The open files of a context, in slots that the context makes at the start.
//
// Many threads can call add(), find() and close() at the same time. There is no
// lock, and no thread waits for another one
// (docs/adr/0010-many-threads-with-one-context.md). A slot goes through these
// steps:
//
//   1. add() counts the file, so that there is a free slot for it, and claims
//      the slot with `is_used`. Now no other thread changes the slot.
//   2. It writes the file into the slot, and then stores `handle` with release.
//      A thread that finds this handle with acquire thus sees all of the file.
//   3. close() replaces `handle` with 0. Only one thread can do this for one
//      handle, so only this thread closes the file. Then it gives the slot free
//      with release, and a claim with acquire sees the empty slot.
class OpenFileTable {
  public:
    // A table with no slots, so it is always full. Use make_slots() next.
    explicit OpenFileTable(const HostAllocator& allocator) noexcept : allocator_(allocator) {}
    ~OpenFileTable();
    OpenFileTable(const OpenFileTable&) = delete;
    OpenFileTable& operator=(const OpenFileTable&) = delete;
    OpenFileTable(OpenFileTable&&) = delete;
    OpenFileTable& operator=(OpenFileTable&&) = delete;

    // Makes the slots, one time, before the first file. On failure, the table
    // stays full.
    [[nodiscard]] std::expected<void, Error> make_slots(std::uint32_t count) noexcept;

    // Takes the file into the table, and gives its handle. When the table is
    // full, it gives Error::too_many_open_files and leaves `file` as it is.
    [[nodiscard]] std::expected<rkpk_file, Error> add(FoundFile&& file) noexcept;
    // The file with this handle, or Error::invalid_handle. The pointer is good
    // until the host closes the file.
    [[nodiscard]] std::expected<const FoundFile*, Error> find(rkpk_file handle) const noexcept;
    // Closes the file with this handle, or gives Error::invalid_handle.
    [[nodiscard]] std::expected<void, Error> close(rkpk_file handle) noexcept;

    // True when a file is open, of all sources or of one. For the calls that run
    // alone only: with other threads, the answer can be old at once.
    [[nodiscard]] bool has_files() const noexcept;
    [[nodiscard]] bool has_files_of(rkpk_source source) const noexcept;

  private:
    struct Slot {
        std::atomic<bool> is_used{false};
        // The handle of the open file, or 0 when there is none.
        std::atomic<rkpk_file> handle{0};
        // Only the thread that claimed the slot changes the two fields below.
        rkpk_file last_handle = 0;
        FoundFile file;
    };
    static_assert(std::atomic<bool>::is_always_lock_free);
    static_assert(std::atomic<rkpk_file>::is_always_lock_free);
    static_assert(std::atomic<std::uint32_t>::is_always_lock_free);

    // Counts one more file, or gives false when the table is full. A look at all
    // slots, one after the other, could miss a slot that another thread gives
    // free at that moment, and say that the table is full when it is not.
    [[nodiscard]] bool count_file() noexcept;
    // Claims a free slot. There is one, because add() counted the file first.
    [[nodiscard]] Slot& claim_slot() noexcept;
    // The slot whose open file has this handle, or null.
    [[nodiscard]] Slot* find_slot(rkpk_file handle) const noexcept;

    // The low bits of a handle that have the number of the slot.
    [[nodiscard]] std::uint32_t slot_number_bits() const noexcept {
        return static_cast<std::uint32_t>(std::bit_width(slots_.size()));
    }

    HostAllocator allocator_;
    std::span<Slot> slots_;
    // The files that are in a slot, and the ones that add() still puts there.
    std::atomic<std::uint32_t> file_count_{0};
};

} // namespace rakit::pack
