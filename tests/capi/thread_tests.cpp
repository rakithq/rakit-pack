// Tests of many threads that use one context at the same time. CI runs them
// with ThreadSanitizer too.
//
// The threads of a test start together and get no order from the test after
// that: a lock or an ordered atomic number in the test could hide a race of the
// library.
#include "desktop/file_system.hpp"
#include "desktop/loose_file_watch.hpp"
#include "desktop/watch_list.hpp"
#include "made_pack.hpp"
#include "rakit_pack.h"
#include "rakit_pack_desktop.h"
#include "rakit_test.hpp"
#include "temporary_folder.hpp"
#include "test_host.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <latch>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

using rakit::pack::desktop::FileStamp;
using rakit::pack::desktop::LooseFileWatch;
using rakit::pack::desktop::WatchList;
using rakit::test::Listed;
using rakit::test::Loaded;
using rakit::test::make_pack;
using rakit::test::TemporaryFolder;
using rakit::test::TestHost;

namespace {

constexpr std::size_t thread_count = 8;
constexpr std::memory_order relaxed = std::memory_order_relaxed;

// Counts the results that are wrong, from all threads.
class Mistakes {
  public:
    void expect(bool is_right) noexcept {
        if (!is_right) {
            count_.fetch_add(1, relaxed);
        }
    }
    [[nodiscard]] std::size_t count() const noexcept { return count_.load(relaxed); }

  private:
    std::atomic<std::size_t> count_{0};
};

// Runs `work(thread)` on all threads at the same time, and waits for them.
template <class Work> void run_threads(const Work& work) {
    std::latch start(static_cast<std::ptrdiff_t>(thread_count));
    std::vector<std::thread> threads;
    threads.reserve(thread_count);
    for (std::size_t thread = 0; thread < thread_count; ++thread) {
        threads.emplace_back([&start, &work, thread] {
            start.arrive_and_wait();
            work(thread);
        });
    }
    for (std::thread& thread : threads) {
        thread.join();
    }
}

// A file of the test sources, and its bytes.
struct KnownFile {
    std::string_view path;
    std::string bytes;
};

// Each file has other bytes, and each byte other neighbors, so that a read from
// a wrong file or a wrong position shows.
std::string pattern(std::size_t size, std::size_t seed) {
    std::string bytes(size, '\0');
    for (std::size_t index = 0; index < size; ++index) {
        bytes[index] = static_cast<char>(((index * 7) + (index / 251) + seed) % 256);
    }
    return bytes;
}

// The files as the game sees them: from two packs, a folder with a start path,
// and a loose file that wins over its pack.
std::vector<KnownFile> known_files() {
    return {
        {.path = "a.bin", .bytes = pattern(5000, 1)},
        {.path = "b.bin", .bytes = pattern(64, 2)},
        {.path = "empty.bin", .bytes = ""},
        {.path = "loose.bin", .bytes = pattern(3000, 3)},
        {.path = "mod/c.bin", .bytes = pattern(4097, 4)},
        {.path = "patch.bin", .bytes = pattern(700, 5)},
    };
}

std::string base_pack() {
    const std::vector<KnownFile> files = known_files();
    return make_pack({
        {"a.bin", files[0].bytes},
        {"b.bin", files[1].bytes},
        {"empty.bin", ""},
        {"loose.bin", "not this one"},
        {"patch.bin", "an old one"},
    });
}

std::string patch_pack() {
    return make_pack({{"patch.bin", known_files()[5].bytes}});
}

// Loads a file and gives its memory back.
void load_and_release(const TestHost& host, const KnownFile& file, Mistakes& mistakes) {
    const Loaded loaded = host.load(file.path);
    mistakes.expect(loaded.result == RKPK_OK && loaded.text == file.bytes);
}

// Lists all files of the test sources. The packs are files in their folder, so
// the list has them too.
void list_all(const TestHost& host, const std::vector<std::string>& expected, Mistakes& mistakes) {
    const Listed listed = host.list("/");
    mistakes.expect(listed.result == RKPK_OK && listed.paths == expected);
    mistakes.expect(host.list("mod/").paths == std::vector<std::string>{"/mod/c.bin"});
}

// Reads all of an open file in parts, in an order that is not the one of the
// file.
void read_parts(const TestHost& host, rkpk_file open, const KnownFile& file, Mistakes& mistakes) {
    constexpr std::size_t part_size = 700;
    std::uint64_t size = 0;
    mistakes.expect(rkpk_file_get_size(host.context, open, &size) == RKPK_OK &&
                    size == file.bytes.size());
    const std::size_t part_count = (file.bytes.size() / part_size) + 1;
    for (std::size_t part = part_count; part > 0; --part) {
        const std::size_t position = (part - 1) * part_size;
        const Loaded read = host.read(open, position, part_size);
        mistakes.expect(read.result == RKPK_OK &&
                        read.text == std::string_view(file.bytes).substr(position, part_size));
    }
    // At the end of the file.
    mistakes.expect(host.read(open, file.bytes.size(), 1).text.empty());
}

bool is_invalid(const TestHost& host, rkpk_file file) {
    std::uint64_t size = 0;
    return rkpk_file_get_size(host.context, file, &size) == RKPK_ERROR_INVALID_HANDLE &&
           host.read(file, 0, 1).result == RKPK_ERROR_INVALID_HANDLE &&
           rkpk_file_close(host.context, file) == RKPK_ERROR_INVALID_HANDLE;
}

// Each thread loads a file, opens another one, reads it and closes it, and lists
// all files, many times. The table has one slot for each thread, so no open can fail.
void use_all_files(const TestHost& host, std::size_t rounds) {
    const std::vector<KnownFile> files = known_files();
    const std::vector<std::string> paths{
        "/a.bin",     "/b.bin",     "/base.rkpk", "/empty.bin",
        "/loose.bin", "/mod/c.bin", "/patch.bin", "/patch.rkpk",
    };
    Mistakes mistakes;
    run_threads([&](std::size_t thread) {
        for (std::size_t round = 0; round < rounds; ++round) {
            list_all(host, paths, mistakes);
            load_and_release(host, files[(round + thread) % files.size()], mistakes);
            const KnownFile& file = files[((round * 5) + thread) % files.size()];
            const rkpk_file open = host.open(file.path);
            mistakes.expect(open != 0);
            read_parts(host, open, file, mistakes);
            mistakes.expect(host.load("missing.bin").result == RKPK_ERROR_NOT_FOUND);
            mistakes.expect(rkpk_file_close(host.context, open) == RKPK_OK);
            // Another thread can have a new file in the same slot now.
            mistakes.expect(is_invalid(host, open));
        }
    });
    CHECK(mistakes.count() == 0);
}

// Waits until this thread sees the open file of a handle that it got with no
// order. A processor can show the handle first, and the change of the library
// after it. Gives false when the file does not come.
bool wait_for_file(const TestHost& host, rkpk_file file) {
    for (int tries = 0; tries < 10'000; ++tries) {
        std::uint64_t size = 0;
        if (rkpk_file_get_size(host.context, file, &size) == RKPK_OK) {
            return true;
        }
        std::this_thread::yield();
    }
    return false;
}

// Two threads and the file that goes from one to the other.
struct Pair {
    std::atomic<rkpk_file> given{0};
    std::atomic<std::size_t> closed{0};
};

void open_and_give(const TestHost& host, const KnownFile& file, Pair& pair, std::size_t rounds) {
    for (std::size_t round = 0; round < rounds; ++round) {
        const rkpk_file open = host.open(file.path);
        // After a failure, the other thread gets a wrong handle: with 0, both
        // threads would wait and never end.
        pair.given.store(open != 0 ? open : ~rkpk_file{0}, relaxed);
        while (pair.closed.load(relaxed) == round) {
            std::this_thread::yield();
        }
    }
}

void take_and_close(const TestHost& host, const KnownFile& file, Pair& pair, std::size_t rounds,
                    Mistakes& mistakes) {
    for (std::size_t round = 0; round < rounds; ++round) {
        rkpk_file open = 0;
        while (open == 0) {
            open = pair.given.exchange(0, relaxed);
            std::this_thread::yield();
        }
        mistakes.expect(wait_for_file(host, open));
        read_parts(host, open, file, mistakes);
        mistakes.expect(rkpk_file_close(host.context, open) == RKPK_OK);
        pair.closed.store(round + 1, relaxed);
    }
}

} // namespace

TEST_CASE("many threads load, open, read, close and list in one context") {
    TestHost host;
    host.files.add("game/base.rkpk", base_pack());
    host.files.add("game/patch.rkpk", patch_pack());
    host.files.add("game/loose.bin", known_files()[3].bytes);
    host.files.add("data/c.bin", known_files()[4].bytes);
    host.desc.max_open_files = thread_count;
    REQUIRE(host.create() == RKPK_OK);
    REQUIRE(host.add_pack("game/base.rkpk") != 0);
    REQUIRE(host.add_folder("data", "mod") != 0);
    REQUIRE(host.add_pack("game/patch.rkpk") != 0);

    use_all_files(host, 500);

    // Only the two packs are open, and all memory came back.
    CHECK(host.files.open_files() == 2);
    CHECK(host.allocator.live_allocations(RKPK_MEMORY_TAG_FILE) == 0);
    CHECK(host.allocator.live_allocations(RKPK_MEMORY_TAG_LIST) == 0);
    CHECK(host.allocator.errors() == 0);
    host.destroy();
    CHECK(host.allocator.live_allocations() == 0);
}

TEST_CASE("many threads use the desktop file functions in one context") {
    const TemporaryFolder game("threads_game");
    const TemporaryFolder data("threads_data");
    const std::string base = game.write(u8"base.rkpk", base_pack());
    const std::string patch = game.write(u8"patch.rkpk", patch_pack());
    static_cast<void>(game.write(u8"loose.bin", known_files()[3].bytes));
    static_cast<void>(data.write(u8"c.bin", known_files()[4].bytes));
    TestHost host;
    REQUIRE(rkpk_desktop_files_get_functions(&host.functions) == RKPK_OK);
    host.desc.max_open_files = thread_count;
    REQUIRE(host.create() == RKPK_OK);
    REQUIRE(host.add_pack(base) != 0);
    REQUIRE(host.add_folder(data.path(), "mod") != 0);
    REQUIRE(host.add_pack(patch) != 0);

    use_all_files(host, 100);

    CHECK(host.allocator.live_allocations(RKPK_MEMORY_TAG_FILE) == 0);
    CHECK(host.allocator.live_allocations(RKPK_MEMORY_TAG_LIST) == 0);
    CHECK(host.allocator.errors() == 0);
}

TEST_CASE("many threads read the same open files") {
    TestHost host;
    host.files.add("game/base.rkpk", base_pack());
    host.files.add("game/loose.bin", known_files()[3].bytes);
    REQUIRE(host.create() == RKPK_OK);
    REQUIRE(host.add_pack("game/base.rkpk") != 0);
    const std::vector<KnownFile> files = known_files();
    const rkpk_file packed = host.open(files[0].path);
    const rkpk_file loose = host.open(files[3].path);

    Mistakes mistakes;
    run_threads([&](std::size_t /*thread*/) {
        for (std::size_t round = 0; round < 200; ++round) {
            read_parts(host, packed, files[0], mistakes);
            read_parts(host, loose, files[3], mistakes);
        }
    });
    CHECK(mistakes.count() == 0);
    CHECK(rkpk_file_close(host.context, packed) == RKPK_OK);
    CHECK(rkpk_file_close(host.context, loose) == RKPK_OK);
}

// One thread opens a file, and another one reads and closes it. The test gives
// the handle on with no order, so that only the library makes sure that a thread
// that sees the file sees all of it.
TEST_CASE("open file goes from one thread to another one") {
    TestHost host;
    host.files.add("game/base.rkpk", base_pack());
    host.files.add("game/loose.bin", known_files()[3].bytes);
    REQUIRE(host.create() == RKPK_OK);
    REQUIRE(host.add_pack("game/base.rkpk") != 0);
    const std::vector<KnownFile> files = known_files();

    constexpr std::size_t rounds = 500;
    std::vector<Pair> pairs(thread_count / 2);
    Mistakes mistakes;
    run_threads([&](std::size_t thread) {
        Pair& pair = pairs[thread / 2];
        const KnownFile& file = files[thread / 2];
        if (thread % 2 == 0) {
            open_and_give(host, file, pair, rounds);
        } else {
            take_and_close(host, file, pair, rounds, mistakes);
        }
    });
    CHECK(mistakes.count() == 0);
    CHECK(host.files.open_files() == 1);
}

TEST_CASE("only one of many threads closes a file") {
    constexpr std::size_t rounds = 300;
    TestHost host;
    host.files.add("data/a.txt", "text");
    REQUIRE(host.create() == RKPK_OK);
    host.add_folder("data");
    for (std::size_t round = 0; round < rounds; ++round) {
        const rkpk_file file = host.open("a.txt");
        std::atomic<std::size_t> closed{0};
        Mistakes mistakes;
        run_threads([&](std::size_t /*thread*/) {
            const rkpk_result result = rkpk_file_close(host.context, file);
            if (result == RKPK_OK) {
                closed.fetch_add(1, relaxed);
            } else {
                mistakes.expect(result == RKPK_ERROR_INVALID_HANDLE);
            }
        });
        CHECK(closed.load() == 1);
        CHECK(mistakes.count() == 0);
        // Two closes would make this number wrap around.
        CHECK(host.files.open_files() == 0);
    }
}

TEST_CASE("many threads never have more open files than the maximum") {
    constexpr std::uint32_t maximum = 3;
    TestHost host;
    host.files.add("data/a.txt", "text");
    host.desc.max_open_files = maximum;
    REQUIRE(host.create() == RKPK_OK);
    host.add_folder("data");

    Mistakes mistakes;
    std::atomic<std::size_t> open_files{0};
    run_threads([&](std::size_t /*thread*/) {
        for (std::size_t round = 0; round < 2000; ++round) {
            rkpk_file file = 0;
            const rkpk_result result = rkpk_file_open(host.context, "a.txt", 5, &file);
            if (result != RKPK_OK) {
                mistakes.expect(result == RKPK_ERROR_TOO_MANY_OPEN_FILES && file == 0);
                continue;
            }
            mistakes.expect(open_files.fetch_add(1, relaxed) < maximum);
            mistakes.expect(host.read(file, 0, 10).text == "text");
            open_files.fetch_sub(1, relaxed);
            mistakes.expect(rkpk_file_close(host.context, file) == RKPK_OK);
        }
    });
    CHECK(mistakes.count() == 0);
    CHECK(host.files.open_files() == 0);
    // No slot got lost: all of them take a file again, and no more.
    std::array<rkpk_file, maximum> files{};
    std::ranges::generate(files, [&host] { return host.open("a.txt"); });
    CHECK(std::ranges::find(files, rkpk_file{0}) == files.end());
    CHECK(host.open("a.txt") == 0);
    for (const rkpk_file file : files) {
        CHECK(rkpk_file_close(host.context, file) == RKPK_OK);
    }
}

// Two threads poll one watch, and one of them loads each changed file again. The
// other threads load files that are new to the watch at the same time.
TEST_CASE("many threads load files while two of them poll a watch") {
    constexpr std::size_t rounds = 300;
    // The time of change of all files. The test never puts the threads in an order.
    std::atomic<std::int64_t> saved{1};
    LooseFileWatch watch(
        [](void* user_data, std::string_view /*place*/) noexcept {
            const auto& time = *static_cast<const std::atomic<std::int64_t>*>(user_data);
            return FileStamp{.exists = true, .time = time.load(relaxed), .size = 4};
        },
        &saved);
    TestHost host;
    host.files.add("game/base.rkpk", base_pack());
    host.files.add("data/a.txt", "text");
    host.desc.lookup = watch.lookup();
    REQUIRE(host.create() == RKPK_OK);
    REQUIRE(host.add_folder("data") != 0);
    REQUIRE(host.add_pack("game/base.rkpk") != 0);
    CHECK(host.load("a.txt").text == "text");

    struct Game {
        const TestHost* host = nullptr;
        Mistakes mistakes;
        std::atomic<std::size_t> reports{0};
        // Two polls at the same time must not call the game twice.
        std::atomic<std::size_t> calls{0};
    } game;
    game.host = &host;
    const auto changed = [](void* user_data, const char* path, std::size_t path_length) {
        auto& self = *static_cast<Game*>(user_data);
        self.mistakes.expect(self.calls.fetch_add(1, relaxed) == 0);
        const std::string_view name(path, path_length);
        self.mistakes.expect(name == "a.txt" || name.starts_with("missing"));
        if (name == "a.txt") {
            self.mistakes.expect(self.host->load(name).text == "text");
            self.reports.fetch_add(1, relaxed);
        }
        self.calls.fetch_sub(1, relaxed);
    };
    run_threads([&](std::size_t thread) {
        std::chrono::steady_clock::time_point now{};
        for (std::size_t round = 0; round < rounds; ++round) {
            if (thread < 2) {
                saved.fetch_add(round % 10 == 0 ? 1 : 0, relaxed);
                now += WatchList::settle_time;
                game.mistakes.expect(watch.poll(now, changed, &game) == RKPK_OK);
                continue;
            }
            game.mistakes.expect(host.load("a.txt").text == "text");
            const std::string missing = "missing" + std::to_string((thread * rounds) + round);
            game.mistakes.expect(host.load(missing).result == RKPK_ERROR_NOT_FOUND);
        }
    });
    // No poll of the threads left the watch in a wrong state.
    game.reports.store(0);
    saved.fetch_add(1);
    const std::chrono::steady_clock::time_point end = std::chrono::steady_clock::now();
    CHECK(watch.poll(end, changed, &game) == RKPK_OK);
    CHECK(watch.poll(end + WatchList::settle_time, changed, &game) == RKPK_OK);
    CHECK(game.reports.load() == 1);
    CHECK(game.mistakes.count() == 0);
}
