// Tests of the watch of loose files. Most of them give it fake file states and fake
// times, so that they need no wait and no file system.
#include "desktop/file_system.hpp"
#include "desktop/loose_file_watch.hpp"
#include "desktop_files.hpp"
#include "global_new_counter.hpp"
#include "made_pack.hpp"
#include "rakit_pack.h"
#include "rakit_pack_desktop.h"
#include "rakit_test.hpp"
#include "temporary_folder.hpp"
#include "test_host.hpp"

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <functional>
#include <map>
#include <string>
#include <string_view>
#include <system_error>
#include <thread>
#include <utility>
#include <vector>

using rakit::pack::desktop::FileStamp;
using rakit::pack::desktop::LooseFileWatch;
using rakit::test::desktop_functions;
using rakit::test::make_pack;
using rakit::test::TemporaryFolder;
using rakit::test::TestHost;
using std::chrono::milliseconds;

namespace {

using Paths = std::vector<std::string>;
using Time = std::chrono::steady_clock::time_point;

// Gets the paths of a poll, and can do more work in the callback, as a game does.
struct Changes {
    Paths paths;
    std::function<void(std::string_view)> then;

    static void add(void* user_data, const char* path, std::size_t path_length) noexcept {
        auto& changes = *static_cast<Changes*>(user_data);
        changes.paths.emplace_back(path, path_length);
        if (changes.then) {
            changes.then({path, path_length});
        }
    }
};

// A host with files in memory and a watch that sees them.
class WatchedHost {
  public:
    // Uses the watch of `other`, when there is one.
    explicit WatchedHost(WatchedHost* other = nullptr) {
        host_.desc.lookup = (other != nullptr ? *other : *this).watch_.lookup();
        CHECK(host_.create() == RKPK_OK);
    }

    [[nodiscard]] TestHost& host() noexcept { return host_; }

    // Saves a file: the bytes and a new time of change.
    void save(const std::string& place, std::string text) {
        stamps_[place] = FileStamp{.exists = true, .time = ++last_time_, .size = text.size()};
        host_.files.add(place, std::move(text));
    }
    void remove(std::string_view place) {
        stamps_.erase(stamps_.find(place));
        host_.files.remove(place);
    }

    // Moves the time on, and polls.
    rkpk_result poll_after(milliseconds time, Changes& changes) noexcept {
        now_ += time;
        return watch_.poll(now_, &Changes::add, &changes);
    }
    Paths poll_after(milliseconds time) {
        Changes changes;
        CHECK(poll_after(time, changes) == RKPK_OK);
        return changes.paths;
    }
    // Lets a change settle, and gives what the last poll gives.
    Paths settle() {
        CHECK(poll_after(milliseconds(10)).empty());
        return poll_after(milliseconds(100));
    }

  private:
    static FileStamp stamp(void* user_data, std::string_view place) noexcept {
        const auto& self = *static_cast<const WatchedHost*>(user_data);
        const auto found = self.stamps_.find(place);
        return found != self.stamps_.end() ? found->second : FileStamp();
    }

    std::map<std::string, FileStamp, std::less<>> stamps_;
    std::int64_t last_time_ = 0;
    Time now_;
    // Before the host, whose context calls it.
    LooseFileWatch watch_{&WatchedHost::stamp, this};

    TestHost host_;
};

} // namespace

TEST_CASE("watch reports a changed file one time after it stays the same for 100 ms") {
    WatchedHost game;
    game.save("data/a.txt", "old");
    game.host().add_folder("data");
    CHECK(game.host().load("a.txt").text == "old");
    CHECK(game.settle().empty());

    game.save("data/a.txt", "new");
    CHECK(game.poll_after(milliseconds(1)).empty());
    CHECK(game.poll_after(milliseconds(99)).empty());
    CHECK(game.poll_after(milliseconds(1)) == Paths{"a.txt"});
    CHECK(game.settle().empty());
}

TEST_CASE("watch reports a new loose file of a packed file, and its delete") {
    WatchedHost game;
    game.host().files.add("game/base.rkpk", make_pack({{"a.txt", "pack"}}));
    game.host().add_pack("game/base.rkpk");
    CHECK(game.host().load("a.txt").text == "pack");

    game.save("game/a.txt", "loose");
    CHECK(game.settle() == Paths{"a.txt"});
    CHECK(game.host().load("a.txt").text == "loose");
    game.remove("game/a.txt");
    CHECK(game.settle() == Paths{"a.txt"});
    CHECK(game.host().load("a.txt").text == "pack");
}

TEST_CASE("watch reports two names of one file exactly as the game gave them") {
    WatchedHost game;
    game.save("data/a.txt", "old");
    game.host().add_folder("data");
    CHECK(game.host().load("a.txt").text == "old");
    CHECK(game.host().load("/a.txt").text == "old");

    game.save("data/a.txt", "new");
    CHECK(game.settle() == (Paths{"a.txt", "/a.txt"}));
}

TEST_CASE("watch reports the path and not the place of a source with a start path") {
    WatchedHost game;
    game.save("mods/a.txt", "old");
    game.host().add_folder("mods", "player");
    const rkpk_file file = game.host().open("player/a.txt");
    CHECK(rkpk_file_close(game.host().context, file) == RKPK_OK);

    game.save("mods/a.txt", "new");
    CHECK(game.settle() == Paths{"player/a.txt"});
}

TEST_CASE("watch does not report a new file that the game never asked for") {
    WatchedHost game;
    game.host().add_folder("data");
    CHECK(game.host().load("a.txt").result == RKPK_ERROR_NOT_FOUND);

    game.save("data/b.txt", "new");
    CHECK(game.settle().empty());
    // The game asked for this one when it was not there.
    game.save("data/a.txt", "new");
    CHECK(game.settle() == Paths{"a.txt"});
}

TEST_CASE("watch gives a path one time when two of its places changed") {
    WatchedHost game;
    game.host().add_folder("data");
    game.host().add_folder("mods");
    CHECK(game.host().load("a.txt").result == RKPK_ERROR_NOT_FOUND);
    CHECK(game.host().load("b.txt").result == RKPK_ERROR_NOT_FOUND);

    game.save("data/a.txt", "data");
    game.save("data/b.txt", "data");
    game.save("mods/a.txt", "mods");
    CHECK(game.settle() == (Paths{"a.txt", "b.txt"}));
    CHECK(game.settle().empty());
}

TEST_CASE("watch reports a change that a load saw before the poll") {
    WatchedHost game;
    game.save("data/a.txt", "old");
    game.host().add_folder("data");
    CHECK(game.host().load("a.txt").text == "old");

    // Another part of the game can still have the old bytes.
    game.save("data/a.txt", "new");
    CHECK(game.host().load("a.txt").text == "new");
    CHECK(game.settle() == Paths{"a.txt"});
}

TEST_CASE("watch callback can load the changed file and files that are new to the watch") {
    WatchedHost game;
    game.save("data/a.txt", "old");
    game.save("data/b.txt", "old");
    game.host().add_folder("data");
    CHECK(game.host().load("a.txt").text == "old");
    CHECK(game.host().load("b.txt").text == "old");
    game.save("data/a.txt", "new a");
    game.save("data/b.txt", "new b");
    CHECK(game.poll_after(milliseconds(10)).empty());

    Paths texts;
    Changes changes;
    changes.then = [&](std::string_view path) {
        texts.push_back(game.host().load(path).text);
        // The watch must make room for the new records while the poll still has a
        // path to give.
        for (int index = 0; index < 100; ++index) {
            const std::string missing = std::string(path) + std::to_string(index);
            CHECK(game.host().load(missing).result == RKPK_ERROR_NOT_FOUND);
        }
    };
    CHECK(game.poll_after(milliseconds(100), changes) == RKPK_OK);
    CHECK(changes.paths == (Paths{"a.txt", "b.txt"}));
    CHECK(texts == (Paths{"new a", "new b"}));
    game.save("data/b.txt99", "new");
    CHECK(game.settle() == Paths{"b.txt99"});
}

TEST_CASE("watch gives all of many files that change together") {
    WatchedHost game;
    game.host().add_folder("data");
    Paths expected;
    for (int index = 0; index < 100; ++index) {
        expected.push_back(std::to_string(index) + ".txt");
        CHECK(game.host().load(expected.back()).result == RKPK_ERROR_NOT_FOUND);
    }
    for (const std::string& path : expected) {
        game.save("data/" + path, "new");
    }
    CHECK(game.settle() == expected);
}

TEST_CASE("watch poll from its callback does nothing") {
    WatchedHost game;
    game.host().add_folder("data");
    for (const std::string_view path : {"a.txt", "b.txt"}) {
        CHECK(game.host().load(path).result == RKPK_ERROR_NOT_FOUND);
    }
    game.save("data/a.txt", "new");
    game.save("data/b.txt", "new");
    CHECK(game.poll_after(milliseconds(10)).empty());

    Changes inner;
    Changes changes;
    changes.then = [&](std::string_view /*path*/) {
        CHECK(game.poll_after(milliseconds(0), inner) == RKPK_OK);
    };
    CHECK(game.poll_after(milliseconds(100), changes) == RKPK_OK);
    CHECK(changes.paths == (Paths{"a.txt", "b.txt"}));
    CHECK(inner.paths.empty());
    // The next poll works again.
    game.remove("data/b.txt");
    CHECK(game.settle() == Paths{"b.txt"});
}

TEST_CASE("watch serves more than one context") {
    WatchedHost game;
    game.host().add_folder("data");
    CHECK(game.host().load("a.txt").result == RKPK_ERROR_NOT_FOUND);
    {
        WatchedHost other(&game);
        other.host().add_folder("data");
        other.host().add_folder("mods");
        CHECK(other.host().load("a.txt").result == RKPK_ERROR_NOT_FOUND);
    }
    game.save("data/a.txt", "new");
    CHECK(game.settle() == Paths{"a.txt"});
    game.save("mods/a.txt", "new");
    CHECK(game.settle() == Paths{"a.txt"});
}

TEST_CASE("watch with no memory for a record reports it one time in the next poll") {
    WatchedHost game;
    game.host().add_folder("data");
    // The library never gives such a path, so it stands for a failed allocation.
    const std::string long_path(100'000, 'a');
    const rkpk_lookup& lookup = game.host().desc.lookup;
    lookup.callback(lookup.user_data, long_path.data(), long_path.size(), "data/a", 6);
    CHECK(game.host().load("b.txt").result == RKPK_ERROR_NOT_FOUND);
    game.save("data/b.txt", "new");

    Changes changes;
    CHECK(game.poll_after(milliseconds(10), changes) == RKPK_ERROR_OUT_OF_MEMORY);
    // The other files still have their reports.
    CHECK(game.poll_after(milliseconds(100), changes) == RKPK_OK);
    CHECK(changes.paths == Paths{"b.txt"});
}

TEST_CASE("watch takes the longest path and the longest place") {
    WatchedHost game;
    const std::string folder(4096, 'p');
    const std::string path = "/" + std::string(1024, 'a');
    REQUIRE(game.host().add_folder(folder) != 0);
    CHECK(game.host().load(path).result == RKPK_ERROR_NOT_FOUND);

    game.save(folder + path, "new");
    CHECK(game.settle() == Paths{path});
}

namespace {

// A host with the desktop file functions and a watch of real files, at fake times.
class DesktopHost {
  public:
    explicit DesktopHost(std::string_view place) {
        host_.functions = desktop_functions();
        host_.desc.lookup = watch_.lookup();
        CHECK(host_.create() == RKPK_OK);
        CHECK(host_.add_folder(place) != 0);
    }

    [[nodiscard]] TestHost& host() noexcept { return host_; }

    Paths settle() {
        Changes changes;
        for (const milliseconds time : {milliseconds(10), milliseconds(100)}) {
            now_ += time;
            CHECK(watch_.poll(now_, &Changes::add, &changes) == RKPK_OK);
        }
        return changes.paths;
    }

  private:
    LooseFileWatch watch_;
    Time now_;

    TestHost host_;
};

} // namespace

TEST_CASE("watch sees real files that appear, change, move and disappear") {
    const TemporaryFolder folder("watch_real");
    DesktopHost game(folder.path());
    const std::string name = "menü.txt";
    CHECK(game.host().load(name).result == RKPK_ERROR_NOT_FOUND);
    CHECK(game.settle().empty());

    static_cast<void>(folder.write(u8"menü.txt", "one"));
    CHECK(game.settle() == Paths{name});
    CHECK(game.host().load(name).text == "one");
    static_cast<void>(folder.write(u8"menü.txt", "second"));
    CHECK(game.settle() == Paths{name});
    // Many editors write a new file and give it the name of the old one.
    static_cast<void>(folder.write(u8"new.tmp", "the third"));
    const std::filesystem::path root(folder.path());
    std::error_code error;
    std::filesystem::rename(root / u8"new.tmp", root / u8"menü.txt", error);
    CHECK(!error);
    CHECK(game.settle() == Paths{name});
    CHECK(game.host().load(name).text == "the third");
    CHECK(std::filesystem::remove(root / u8"menü.txt", error));
    CHECK(game.settle() == Paths{name});
    CHECK(game.settle().empty());
}

TEST_CASE("watch takes a folder as no file") {
    const TemporaryFolder folder("watch_folder");
    DesktopHost game(folder.path());
    CHECK(game.host().load("levels").result == RKPK_ERROR_NOT_FOUND);

    const std::filesystem::path levels = std::filesystem::path(folder.path()) / "levels";
    std::error_code error;
    CHECK(std::filesystem::create_directory(levels, error));
    CHECK(game.settle().empty());
    CHECK(std::filesystem::create_directory(levels / "first", error));
    CHECK(game.settle().empty());
    CHECK(std::filesystem::remove_all(levels, error) == 2);
    static_cast<void>(folder.write(u8"levels", "a file"));
    CHECK(game.settle() == Paths{"levels"});
}

TEST_CASE("watch sees a change of the file behind a link") {
    const TemporaryFolder folder("watch_link");
    static_cast<void>(folder.write(u8"target.txt", "old"));
    const std::filesystem::path root(folder.path());
    std::error_code error;
    std::filesystem::create_symlink("target.txt", root / "link.txt", error);
    if (error) {
        std::printf("note: the system makes no link (%s), so there is no test\n",
                    error.message().c_str());
        return;
    }
    DesktopHost game(folder.path());
    CHECK(game.host().load("link.txt").text == "old");
    CHECK(game.settle().empty());

    static_cast<void>(folder.write(u8"target.txt", "the new text"));
    CHECK(game.settle() == Paths{"link.txt"});
    CHECK(std::filesystem::remove(root / "target.txt", error));
    CHECK(game.settle() == Paths{"link.txt"});
    CHECK(game.host().load("link.txt").result == RKPK_ERROR_NOT_FOUND);
}

#ifdef _WIN32
TEST_CASE("watch sees a file at a place with the prefix for long paths") {
    const TemporaryFolder folder("watch_prefix");
    DesktopHost game(R"(\\?\)" + folder.path());
    static_cast<void>(folder.write(u8"a.txt", "old"));
    CHECK(game.host().load("a.txt").text == "old");

    static_cast<void>(folder.write(u8"a.txt", "the new text"));
    CHECK(game.settle() == Paths{"a.txt"});
}
#endif

TEST_CASE("watch functions report a changed file to the game") {
    const TemporaryFolder folder("watch_functions");
    rkpk_desktop_watch* watch = nullptr;
    REQUIRE(rkpk_desktop_watch_create(&watch) == RKPK_OK);
    {
        TestHost host;
        host.functions = desktop_functions();
        CHECK(rkpk_desktop_watch_get_lookup(watch, &host.desc.lookup) == RKPK_OK);
        CHECK(host.create() == RKPK_OK);
        host.add_folder(folder.path());
        CHECK(host.load("a.txt").result == RKPK_ERROR_NOT_FOUND);
        static_cast<void>(folder.write(u8"a.txt", "new"));

        // Only this test uses the real clock.
        Changes changes;
        const Time start = std::chrono::steady_clock::now();
        while (changes.paths.empty() &&
               std::chrono::steady_clock::now() - start < std::chrono::seconds(30)) {
            CHECK(rkpk_desktop_watch_poll(watch, &Changes::add, &changes) == RKPK_OK);
            std::this_thread::sleep_for(milliseconds(5));
        }
        CHECK(changes.paths == Paths{"a.txt"});
        CHECK(std::chrono::steady_clock::now() - start >= milliseconds(100));
    }
    CHECK(rkpk_desktop_watch_destroy(watch) == RKPK_OK);
}

TEST_CASE("watch takes its memory from the C heap and not from the operator new of the game") {
    const std::size_t before = rakit::test::global_new_calls();
    rkpk_desktop_watch* watch = nullptr;
    REQUIRE(rkpk_desktop_watch_create(&watch) == RKPK_OK);
    rkpk_lookup lookup{};
    CHECK(rkpk_desktop_watch_get_lookup(watch, &lookup) == RKPK_OK);
    lookup.callback(lookup.user_data, "a.txt", 5, "data/a.txt", 10);
    CHECK(rkpk_desktop_watch_destroy(watch) == RKPK_OK);
    CHECK(rakit::test::global_new_calls() == before);
}

TEST_CASE("watch functions reject null") {
    rkpk_desktop_watch* watch = nullptr;
    CHECK(rkpk_desktop_watch_create(nullptr) == RKPK_ERROR_INVALID_ARGUMENT);
    REQUIRE(rkpk_desktop_watch_create(&watch) == RKPK_OK);
    CHECK(rkpk_desktop_watch_get_lookup(watch, nullptr) == RKPK_ERROR_INVALID_ARGUMENT);
    rkpk_lookup lookup{};
    CHECK(rkpk_desktop_watch_get_lookup(watch, &lookup) == RKPK_OK);
    CHECK(lookup.callback != nullptr);
    CHECK(rkpk_desktop_watch_get_lookup(nullptr, &lookup) == RKPK_ERROR_INVALID_ARGUMENT);
    CHECK(lookup.callback == nullptr);
    CHECK(lookup.user_data == nullptr);

    Changes changes;
    CHECK(rkpk_desktop_watch_poll(watch, nullptr, &changes) == RKPK_ERROR_INVALID_ARGUMENT);
    CHECK(rkpk_desktop_watch_poll(nullptr, &Changes::add, &changes) == RKPK_ERROR_INVALID_ARGUMENT);
    CHECK(rkpk_desktop_watch_poll(watch, &Changes::add, nullptr) == RKPK_OK);
    CHECK(rkpk_desktop_watch_destroy(watch) == RKPK_OK);
    CHECK(rkpk_desktop_watch_destroy(nullptr) == RKPK_OK);
}
