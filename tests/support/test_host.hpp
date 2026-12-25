// Headless test host: the host side of the C API, for tests.
//
// It gives a context description with a counting allocator and with file
// functions that keep all files in memory.
//
// Many threads can use one context of this host at the same time: the callbacks
// change only atomic numbers. They use no lock and only relaxed order, because
// anything more would put the threads in an order, and ThreadSanitizer would then
// not see a race of the library. The functions that change the host, for example
// MemoryFiles::add(), are for the time when no other thread uses it.
#pragma once

#include "rakit_pack.h"

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

namespace rakit::test {

// A host allocator on the C heap that counts its live blocks and checks each
// release. A block has the alignment that the library asked for, but never a
// larger one, so that a wrong alignment shows in a test.
class CountingAllocator {
  public:
    CountingAllocator() = default;
    CountingAllocator(const CountingAllocator&) = delete;
    CountingAllocator& operator=(const CountingAllocator&) = delete;
    CountingAllocator(CountingAllocator&&) = delete;
    CountingAllocator& operator=(CountingAllocator&&) = delete;
    ~CountingAllocator() = default;

    // The C API view of this allocator.
    rkpk_allocator interface() noexcept;

    // The blocks that the library did not release, of all tags or of one.
    [[nodiscard]] std::size_t live_allocations() const noexcept;
    [[nodiscard]] std::size_t live_allocations(rkpk_memory_tag tag) const noexcept;
    // All allocations so far, without the ones that failed.
    [[nodiscard]] std::size_t total_allocations() const noexcept {
        return total_allocations_.load(relaxed);
    }
    // The size of the last allocation.
    [[nodiscard]] std::size_t last_size() const noexcept { return last_size_.load(relaxed); }
    // Calls that break the contract: a release with a size, alignment or tag
    // that is not the one of the block, or an unknown tag.
    [[nodiscard]] std::size_t errors() const noexcept { return errors_.load(relaxed); }

    // Lets `count` more allocations work. Each one after them fails.
    void fail_after(std::size_t count) noexcept {
        fail_enabled_ = true;
        allocations_before_failure_ = count;
    }
    void stop_failing() noexcept { fail_enabled_ = false; }
    // When true, each block starts one byte after an address with the
    // alignment: a host allocator that breaks its contract.
    void misalign(bool misaligned) noexcept { misaligned_ = misaligned; }

  private:
    static void* allocate(void* user_data, std::size_t size, std::size_t alignment,
                          rkpk_memory_tag tag) noexcept;
    static void deallocate(void* user_data, void* memory, std::size_t size, std::size_t alignment,
                           rkpk_memory_tag tag) noexcept;

    static constexpr std::memory_order relaxed = std::memory_order_relaxed;

    // Made here, so that the allocator itself never calls the global operator
    // new.
    std::vector<std::atomic<std::size_t>> live_by_tag_ = std::vector<std::atomic<std::size_t>>(4);
    std::atomic<std::size_t> total_allocations_{0};
    std::atomic<std::size_t> last_size_{0};
    std::atomic<std::size_t> errors_{0};
    std::size_t allocations_before_failure_ = 0;
    bool fail_enabled_ = false;
    bool misaligned_ = false;
};

// Host file functions with files in memory, by their place.
class MemoryFiles {
  public:
    // Adds or replaces the file at `place`.
    void add(std::string place, std::string text);
    // Deletes the file at `place`, which is not open.
    void remove(std::string_view place);
    // Makes each open of `place` give `result`. RKPK_OK stops that.
    void fail_open(std::string place, rkpk_result result);
    // Makes each read of the file at `place` give `result`. RKPK_OK stops
    // that.
    void fail_read(std::string place, rkpk_result result);
    // Makes a list of the folder at `place` give `result` after its files.
    void fail_list(std::string place, rkpk_result result);
    // Makes the file at `place` end after `size` bytes at a read, but not at
    // an open: another program cut the file after the library opened it.
    void cut(std::string_view place, std::size_t size);
    // Adds bytes to the end of the file at `place`, for the reads of a file
    // that is open and not for its size.
    void grow(std::string_view place, std::string_view text);

    // The C API view of these files.
    rkpk_file_functions interface() noexcept;

    // Files that the library opened and did not close.
    [[nodiscard]] std::size_t open_files() const noexcept;
    // All calls of the open function so far.
    [[nodiscard]] std::size_t open_calls() const noexcept {
        return open_calls_.load(std::memory_order_relaxed);
    }
    // All calls of the list function so far.
    [[nodiscard]] std::size_t list_calls() const noexcept {
        return list_calls_.load(std::memory_order_relaxed);
    }
    // The place of the last open on the thread that made this object.
    [[nodiscard]] const std::string& last_place() const noexcept { return last_place_; }

  private:
    struct File {
        std::string text;
        // The size that an open gives.
        std::uint64_t size = 0;
        rkpk_result open_result = RKPK_OK;
        rkpk_result read_result = RKPK_OK;
        std::atomic<std::size_t> open_count{0};
    };

    static rkpk_result open(void* user_data, const char* place, std::size_t place_length,
                            void** out_file, std::uint64_t* out_size) noexcept;
    static rkpk_result read(void* user_data, void* file, std::uint64_t position, void* buffer,
                            std::size_t size, std::size_t* out_size) noexcept;
    static void close(void* user_data, void* file) noexcept;
    static rkpk_result list(void* user_data, const char* place, std::size_t place_length,
                            rkpk_list_callback callback, void* callback_data) noexcept;

    std::map<std::string, std::unique_ptr<File>, std::less<>> files_;
    std::map<std::string, rkpk_result, std::less<>> list_results_;
    std::string last_place_;
    std::thread::id owner_ = std::this_thread::get_id();
    std::atomic<std::size_t> open_calls_{0};
    std::atomic<std::size_t> list_calls_{0};
};

// The bytes from a load or a read, copied, with the result. The library got the
// memory back already.
struct Loaded {
    rkpk_result result = RKPK_OK;
    std::string text;
};

// The paths from a list, in the order of the calls, with the result.
struct Listed {
    rkpk_result result = RKPK_OK;
    std::vector<std::string> paths;
};

// A full host: the allocator, the files and a context description.
class TestHost {
  public:
    TestHost() noexcept : functions(files.interface()) {
        desc.struct_size = sizeof(desc);
        desc.version = RKPK_VERSION;
        desc.allocator = allocator.interface();
        desc.files = &functions;
    }
    ~TestHost() { rkpk_context_destroy(context); }
    TestHost(const TestHost&) = delete;
    TestHost& operator=(const TestHost&) = delete;
    TestHost(TestHost&&) = delete;
    TestHost& operator=(TestHost&&) = delete;

    // Makes the context of this host.
    rkpk_result create() noexcept { return rkpk_context_create(&desc, &context); }
    // Destroys the context of this host.
    void destroy() noexcept {
        rkpk_context_destroy(context);
        context = nullptr;
    }
    // Adds a folder source, and gives its handle or 0.
    // NOLINTNEXTLINE(modernize-use-nodiscard): most tests need only the source, not its handle.
    rkpk_source add_folder(std::string_view place, std::string_view start_path = {}) const noexcept;
    // Adds a pack source, and gives its handle or 0.
    // NOLINTNEXTLINE(modernize-use-nodiscard): most tests need only the source, not its handle.
    rkpk_source add_pack(std::string_view place, rkpk_source_flags flags = 0,
                         std::string_view start_path = {}) const noexcept;
    // Loads a file, copies its bytes and releases them.
    [[nodiscard]] Loaded load(std::string_view path) const;
    // Opens a file, and gives its handle or 0.
    [[nodiscard]] rkpk_file open(std::string_view path) const noexcept;
    // Reads up to `size` bytes at `position` of an open file.
    [[nodiscard]] Loaded read(rkpk_file file, std::uint64_t position, std::size_t size) const;
    // Lists all files below `path`.
    [[nodiscard]] Listed list(std::string_view path) const;

    CountingAllocator allocator;
    MemoryFiles files;
    rkpk_file_functions functions;
    rkpk_context_desc desc{};
    rkpk_context* context = nullptr;

  private:
    [[nodiscard]] rkpk_source add_source(rkpk_source_kind kind, std::string_view place,
                                         rkpk_source_flags flags,
                                         std::string_view start_path) const noexcept;
};

} // namespace rakit::test
