// Benchmarks of the C API. Each benchmark prints one JSON line: the times of
// its samples and the allocations of the library in all timed samples
// (docs/benchmarks.md). scripts/compare-benchmarks.py reads these lines.
//
//     rakit_pack_benchmarks [--filter TEXT]

#include "bench_commit.hpp"
#include "pack_writer.hpp"
#include "temporary_folder.hpp"

#include <rakit_pack.h>
#include <rakit_pack_desktop.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <expected>
#include <new>
#include <span>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

namespace {

double now_ms() noexcept {
    using clock = std::chrono::steady_clock;
    return std::chrono::duration<double, std::milli>(clock::now().time_since_epoch()).count();
}

struct Result {
    std::vector<double> times;
    std::size_t allocations = 0;
};

void print(std::string_view name, Result result) {
    std::ranges::sort(result.times);
    const auto at = [&result](double fraction) {
        return result.times[static_cast<std::size_t>(fraction *
                                                     static_cast<double>(result.times.size() - 1))];
    };
    std::printf("{\"benchmark\":\"%.*s\",\"samples\":%zu,\"median_ms\":%.4f,\"p99_ms\":%.4f,"
                "\"min_ms\":%.4f,\"allocations\":%zu,\"commit\":\"%s\"}\n",
                static_cast<int>(name.size()), name.data(), result.times.size(), at(0.5), at(0.99),
                result.times.front(), result.allocations, RAKIT_BENCH_COMMIT);
    std::fflush(stdout);
}

// 100 samples of 10,000,000 calls of rkpk_get_version. A sample
// takes some milliseconds, so that noise of the machine does not change the
// median much. The function gets no allocator, so the allocations are 0.
Result get_version() {
    constexpr int samples = 100;
    constexpr int calls = 10000000;
    Result result;
    std::uint32_t sum = 0;
    for (int sample = 0; sample < samples; ++sample) {
        const double start = now_ms();
        for (int call = 0; call < calls; ++call) {
            sum += rkpk_get_version();
        }
        result.times.push_back(now_ms() - start);
    }
    // Uses the result, so that the compiler keeps the calls.
    if (sum == 0) {
        std::fputs("rkpk_get_version gave 0\n", stderr);
    }
    return result;
}

// A benchmark that did not do its work must not give a time.
void check(bool is_ok, const char* what) {
    if (!is_ok) {
        std::fprintf(stderr, "cannot %s\n", what);
        std::exit(1);
    }
}

// The host allocator. It counts the allocations.
std::size_t allocation_count = 0;

void* allocate(void* /*user_data*/, std::size_t size, std::size_t alignment,
               rkpk_memory_tag /*tag*/) {
    ++allocation_count;
    return ::operator new(size, std::align_val_t(alignment), std::nothrow);
}

void deallocate(void* /*user_data*/, void* memory, std::size_t /*size*/, std::size_t alignment,
                rkpk_memory_tag /*tag*/) {
    ::operator delete(memory, std::align_val_t(alignment));
}

// Keeps the bytes of a new pack in memory.
class MemoryOutput final : public rakit::pack::tool::PackOutput {
  public:
    std::expected<void, std::error_code> append(std::span<const unsigned char> bytes) override {
        bytes_.append(reinterpret_cast<const char*>(bytes.data()), bytes.size());
        return {};
    }
    std::expected<void, std::error_code>
    replace_start(std::span<const unsigned char> bytes) override {
        std::memcpy(bytes_.data(), bytes.data(), bytes.size());
        return {};
    }
    [[nodiscard]] const std::string& bytes() const noexcept { return bytes_; }

  private:
    std::string bytes_;
};

constexpr std::size_t file_count = 10000;
constexpr std::size_t large_size = std::size_t{1024} * 1024;
// After all other paths in the byte order, as the pack writer needs it.
constexpr std::string_view large_path = "world/map.bin";

// A pack with 9,999 small files and one of 1 MB, and the same large file next to
// it, all in a temporary folder.
class GameFiles {
  public:
    GameFiles() {
        paths_.reserve(file_count);
        for (std::size_t index = 0; index + 1 < file_count; ++index) {
            std::array<char, 64> path{};
            std::snprintf(path.data(), path.size(), "textures/area_%03zu/image_%05zu.png",
                          index / 100, index);
            paths_.emplace_back(path.data());
        }
        paths_.emplace_back(large_path);

        std::string large(large_size, '\0');
        std::uint32_t random = 1;
        for (char& byte : large) {
            random = (random * 1664525U) + 1013904223U;
            byte = static_cast<char>(random >> 24U);
        }
        const std::string small(100, 'x');

        MemoryOutput output;
        rakit::pack::tool::PackWriter writer(output);
        for (const std::string& path : paths_) {
            const std::string& text = path == large_path ? large : small;
            const std::span bytes(reinterpret_cast<const unsigned char*>(text.data()), text.size());
            check(writer.add(path, bytes).has_value(), "make the pack");
        }
        check(writer.finish().has_value(), "make the pack");
        pack_ = folder_.write(u8"game.rkpk", output.bytes());
        large_file_ = folder_.write(u8"map.bin", large);
    }

    [[nodiscard]] const std::vector<std::string>& paths() const noexcept { return paths_; }
    [[nodiscard]] const std::string& pack() const noexcept { return pack_; }
    [[nodiscard]] const std::string& large_file() const noexcept { return large_file_; }

  private:
    rakit::test::TemporaryFolder folder_{"pack_benchmarks"};
    std::vector<std::string> paths_;
    std::string pack_;
    std::string large_file_;
};

// A context with the desktop file functions.
class Game {
  public:
    Game() {
        rkpk_file_functions functions = {};
        functions.struct_size = sizeof(functions);
        check(rkpk_desktop_files_get_functions(&functions) == RKPK_OK, "get the file functions");
        rkpk_context_desc desc = {};
        desc.struct_size = sizeof(desc);
        desc.version = RKPK_VERSION;
        desc.allocator.allocate = allocate;
        desc.allocator.deallocate = deallocate;
        desc.files = &functions;
        check(rkpk_context_create(&desc, &context_) == RKPK_OK, "make the context");
    }
    ~Game() { check(rkpk_context_destroy(context_) == RKPK_OK, "destroy the context"); }
    Game(const Game&) = delete;
    Game& operator=(const Game&) = delete;
    Game(Game&&) = delete;
    Game& operator=(Game&&) = delete;

    // Adds the pack as a released game does: with no loose files.
    rkpk_source add(const std::string& pack, rkpk_source_flags flags) {
        rkpk_source_desc desc = {};
        desc.struct_size = sizeof(desc);
        desc.kind = RKPK_SOURCE_KIND_PACK;
        desc.place = pack.data();
        desc.place_length = pack.size();
        desc.flags = RKPK_SOURCE_NO_LOOSE_FILES | flags;
        rkpk_source source = 0;
        check(rkpk_source_add(context_, &desc, &source) == RKPK_OK, "open the pack");
        return source;
    }
    void remove(rkpk_source source) {
        check(rkpk_source_remove(context_, source) == RKPK_OK, "close the pack");
    }
    [[nodiscard]] rkpk_context* context() const noexcept { return context_; }

  private:
    rkpk_context* context_ = nullptr;
};

// Runs `work` for each sample, and counts its time and its allocations.
template <class Work> Result measure(Work work) {
    constexpr int samples = 100;
    Result result;
    // The first run also brings the files into the memory of the system.
    work();
    allocation_count = 0;
    for (int sample = 0; sample < samples; ++sample) {
        const double start = now_ms();
        work();
        result.times.push_back(now_ms() - start);
    }
    result.allocations = allocation_count;
    return result;
}

// Ten pairs of rkpk_source_add and rkpk_source_remove of the pack. One pair is so
// short that noise would hide a change.
Result open_pack_10000_files() {
    constexpr int opens = 10;
    const GameFiles files;
    Game game;
    return measure([&] {
        for (int open = 0; open < opens; ++open) {
            game.remove(game.add(files.pack(), 0));
        }
    });
}

// One search for each path of the pack, with rkpk_file_open and rkpk_file_close.
// The pack is open already, so there is no call of the system.
Result find_10000_paths() {
    const GameFiles files;
    Game game;
    game.add(files.pack(), 0);
    return measure([&] {
        // This step and the number of files have no common factor, so the loop
        // finds each path one time, and not in the order of the file list.
        constexpr std::size_t step = 7919;
        for (std::size_t index = 0; index < file_count; ++index) {
            const std::string& path = files.paths()[index * step % file_count];
            rkpk_file file = 0;
            check(rkpk_file_open(game.context(), path.data(), path.size(), &file) == RKPK_OK,
                  "find a path");
            check(rkpk_file_close(game.context(), file) == RKPK_OK, "close a file");
        }
    });
}

// The loads and reads of the large file in one sample, for the same reason.
constexpr int large_loads = 100;

Result load_large_file(rkpk_source_flags flags) {
    const GameFiles files;
    Game game;
    game.add(files.pack(), flags);
    return measure([&] {
        for (int load = 0; load < large_loads; ++load) {
            const void* data = nullptr;
            std::size_t size = 0;
            check(rkpk_file_load(game.context(), large_path.data(), large_path.size(), &data,
                                 &size) == RKPK_OK &&
                      size == large_size,
                  "load the large file");
            check(rkpk_file_release(game.context(), data, size) == RKPK_OK, "release a file");
        }
    });
}

Result load_1_mb() {
    return load_large_file(0);
}

Result load_1_mb_no_checksum() {
    return load_large_file(RKPK_SOURCE_NO_CHECKSUM);
}

// The same bytes from a normal file with the C library, and memory from the same
// allocator. It uses no code of Rakit Pack.
Result plain_read_1_mb() {
    const GameFiles files;
    return measure([&] {
        for (int read = 0; read < large_loads; ++read) {
            std::FILE* file = std::fopen(files.large_file().c_str(), "rb");
            check(file != nullptr, "open the plain file");
            // With no buffer, the bytes go directly into the memory of the game.
            std::setvbuf(file, nullptr, _IONBF, 0);
            check(std::fseek(file, 0, SEEK_END) == 0, "read the plain file");
            const long size = std::ftell(file);
            check(size == static_cast<long>(large_size) && std::fseek(file, 0, SEEK_SET) == 0,
                  "read the plain file");
            void* data = allocate(nullptr, large_size, RKPK_FILE_ALIGNMENT, RKPK_MEMORY_TAG_FILE);
            check(data != nullptr && std::fread(data, 1, large_size, file) == large_size,
                  "read the plain file");
            std::fclose(file);
            deallocate(nullptr, data, large_size, RKPK_FILE_ALIGNMENT, RKPK_MEMORY_TAG_FILE);
        }
    });
}

} // namespace

int main(int argc, char** argv) {
    std::string_view filter;
    if (argc == 3 && std::strcmp(argv[1], "--filter") == 0) {
        filter = argv[2];
    } else if (argc != 1) {
        std::fprintf(stderr, "usage: %s [--filter TEXT]\n", argv[0]);
        return 2;
    }
    const std::array<std::pair<std::string_view, Result (*)()>, 6> benchmarks = {{
        {"get_version", get_version},
        {"open_pack_10000_files", open_pack_10000_files},
        {"find_10000_paths", find_10000_paths},
        {"load_1_mb", load_1_mb},
        {"load_1_mb_no_checksum", load_1_mb_no_checksum},
        {"plain_read_1_mb", plain_read_1_mb},
    }};
    for (const auto& [name, run] : benchmarks) {
        if (name.find(filter) != std::string_view::npos) {
            print(name, run());
        }
    }
    return 0;
}
