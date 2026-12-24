// Tests of the list of the files below a path, with files in memory.
#include "global_new_counter.hpp"
#include "made_pack.hpp"
#include "rakit_pack.h"
#include "rakit_test.hpp"
#include "test_host.hpp"

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

using rakit::test::Listed;
using rakit::test::make_pack;
using rakit::test::TestHost;

namespace {

using Paths = std::vector<std::string>;

} // namespace

TEST_CASE("list gives the files of a pack in the byte order of their paths") {
    TestHost host;
    // The order of the pack is the one of the list here.
    host.files.add("game/base.rkpk",
                   make_pack({{"a-b.txt", ""}, {"a.txt", ""}, {"a/b.txt", ""}, {"ü.txt", ""}}));
    REQUIRE(host.create() == RKPK_OK);
    host.add_pack("game/base.rkpk", RKPK_SOURCE_NO_LOOSE_FILES);

    const Listed listed = host.list("/");
    CHECK(listed.result == RKPK_OK);
    CHECK(listed.paths == Paths({"/a-b.txt", "/a.txt", "/a/b.txt", "/ü.txt"}));
}

TEST_CASE("list gives a path of more than one source one time") {
    TestHost host;
    host.files.add("base.rkpk", make_pack({{"a/b.txt", "base"}, {"c.txt", "base"}}));
    host.files.add("patch.rkpk", make_pack({{"a.txt", "patch"}, {"a/b.txt", "patch"}}));
    REQUIRE(host.create() == RKPK_OK);
    host.add_pack("base.rkpk", RKPK_SOURCE_NO_LOOSE_FILES);
    host.add_pack("patch.rkpk", RKPK_SOURCE_NO_LOOSE_FILES);

    CHECK(host.list("/").paths == Paths({"/a.txt", "/a/b.txt", "/c.txt"}));
    CHECK(host.load("/a/b.txt").text == "patch");
}

// The host gives its files in another order than the list.
TEST_CASE("list gives the files of a folder and of its subfolders") {
    TestHost host;
    host.files.add("data/a.txt", "");
    host.files.add("data/a/b/c.txt", "");
    host.files.add("data/a-b.txt", "");
    host.files.add("data2/wrong.txt", "");
    REQUIRE(host.create() == RKPK_OK);
    host.add_folder("data");

    CHECK(host.list("/").paths == Paths({"/a-b.txt", "/a.txt", "/a/b/c.txt"}));
}

TEST_CASE("list gives the loose files in the folder of a pack") {
    TestHost host;
    host.files.add("game/base.rkpk", make_pack({{"a.txt", "pack"}, {"b.txt", "pack"}}));
    host.files.add("game/b.txt", "loose");
    host.files.add("game/new.txt", "loose");
    REQUIRE(host.create() == RKPK_OK);
    const rkpk_source pack = host.add_pack("game/base.rkpk");

    // The pack is a file in its folder too.
    CHECK(host.list("/").paths == Paths({"/a.txt", "/b.txt", "/base.rkpk", "/new.txt"}));

    REQUIRE(rkpk_source_remove(host.context, pack) == RKPK_OK);
    host.add_pack("game/base.rkpk", RKPK_SOURCE_NO_LOOSE_FILES);
    const std::size_t calls = host.files.list_calls();
    CHECK(host.list("/").paths == Paths({"/a.txt", "/b.txt"}));
    CHECK(host.files.list_calls() == calls);
}

TEST_CASE("list gives only the files below its path") {
    TestHost host;
    host.files.add("game/base.rkpk", make_pack({
                                         {"sound", "a file"},
                                         {"sound-2/a.wav", ""},
                                         {"sound/b.wav", ""},
                                         {"sound/c/d.wav", ""},
                                         {"text/sound/e.txt", ""},
                                     }));
    host.files.add("game/sound/a.wav", "loose");
    host.files.add("game/sound2/f.wav", "loose");
    REQUIRE(host.create() == RKPK_OK);
    host.add_pack("game/base.rkpk");

    const Paths sound{"/sound/a.wav", "/sound/b.wav", "/sound/c/d.wav"};
    for (const std::string_view path : {"sound", "sound/", "/sound", "/sound/"}) {
        CHECK(host.list(path).paths == sound);
    }
    CHECK(host.list("sound/c").paths == Paths({"/sound/c/d.wav"}));
    // The start of a name, a file, and a folder that is not there.
    for (const std::string_view path : {"soun", "sound/b.wav", "sound/missing", "Sound"}) {
        CHECK(host.list(path).result == RKPK_OK);
        CHECK(host.list(path).paths.empty());
    }
}

TEST_CASE("list takes null, an empty path and a slash as all files") {
    TestHost host;
    host.files.add("data/a.txt", "");
    REQUIRE(host.create() == RKPK_OK);
    host.add_folder("data");

    for (const std::string_view path :
         {std::string_view(), std::string_view(""), std::string_view("/")}) {
        CHECK(host.list(path).paths == Paths({"/a.txt"}));
    }
}

TEST_CASE("list gives the files of a source below its start path") {
    TestHost host;
    host.files.add("one/x/a.txt", "");
    host.files.add("one/b.txt", "");
    host.files.add("two.rkpk", make_pack({{"c.txt", ""}, {"x/d.txt", ""}}));
    host.files.add("three/e.txt", "");
    REQUIRE(host.create() == RKPK_OK);
    host.add_folder("one", "player");
    host.add_pack("two.rkpk", RKPK_SOURCE_NO_LOOSE_FILES, "player/mods");
    host.add_folder("three", "player2");

    const Paths player{
        "/player/b.txt",
        "/player/mods/c.txt",
        "/player/mods/x/d.txt",
        "/player/x/a.txt",
    };
    CHECK(host.list("player").paths == player);
    CHECK(host.list("player/x").paths == Paths({"/player/x/a.txt"}));
    CHECK(host.list("player/mods").paths == Paths({"/player/mods/c.txt", "/player/mods/x/d.txt"}));
    CHECK(host.list("player/mods/x").paths == Paths({"/player/mods/x/d.txt"}));
    CHECK(host.list("player2").paths == Paths({"/player2/e.txt"}));
    CHECK(host.list("/").paths.size() == 5);
    for (const std::string_view path : {"play", "player/mod", "player/mods2", "x", "Player"}) {
        CHECK(host.list(path).result == RKPK_OK);
        CHECK(host.list(path).paths.empty());
    }
    // The list has the path that a load takes.
    for (const std::string& path : host.list("/").paths) {
        CHECK(host.load(path).result == RKPK_OK);
    }
}

TEST_CASE("list rejects a path that breaks the path rules") {
    TestHost host;
    host.files.add("data/a.txt", "");
    REQUIRE(host.create() == RKPK_OK);
    host.add_folder("data");

    for (const std::string_view path :
         {"//", "a//b", "a//", "..", "a/../b", "a\\b", "C:/", "\xFF"}) {
        CHECK(host.list(path).result == RKPK_ERROR_INVALID_PATH);
        CHECK(host.list(path).paths.empty());
    }
    CHECK(host.list(std::string(1024, 'a')).result == RKPK_OK);
    CHECK(host.list(std::string(1025, 'a')).result == RKPK_ERROR_INVALID_PATH);
}

TEST_CASE("list rejects a null context, a null callback and a null path with a length") {
    TestHost host;
    REQUIRE(host.create() == RKPK_OK);
    const rkpk_list_callback callback = [](void* /*user_data*/, const char* /*path*/,
                                           std::size_t /*path_length*/) -> rkpk_list_action {
        return RKPK_LIST_CONTINUE;
    };

    CHECK(rkpk_file_list(nullptr, "a", 1, callback, nullptr) == RKPK_ERROR_INVALID_ARGUMENT);
    CHECK(rkpk_file_list(host.context, "a", 1, nullptr, nullptr) == RKPK_ERROR_INVALID_ARGUMENT);
    CHECK(rkpk_file_list(host.context, nullptr, 1, callback, nullptr) ==
          RKPK_ERROR_INVALID_ARGUMENT);
}

// Any value that the header does not name stops the list too.
TEST_CASE("list stops when the callback says so") {
    TestHost host;
    host.files.add("base.rkpk", make_pack({{"a.txt", ""}, {"b.txt", ""}, {"c.txt", ""}}));
    REQUIRE(host.create() == RKPK_OK);
    host.add_pack("base.rkpk", RKPK_SOURCE_NO_LOOSE_FILES);
    struct Stopping {
        rkpk_list_action action;
        Paths paths;
    };
    for (const rkpk_list_action action : {rkpk_list_action{RKPK_LIST_STOP}, ~rkpk_list_action{0}}) {
        Stopping stopping{.action = action, .paths = {}};
        const rkpk_result result = rkpk_file_list(
            host.context, "/", 1,
            [](void* user_data, const char* path, std::size_t length) -> rkpk_list_action {
                auto& self = *static_cast<Stopping*>(user_data);
                self.paths.emplace_back(path, length);
                return self.paths.size() == 2 ? self.action : rkpk_list_action{RKPK_LIST_CONTINUE};
            },
            &stopping);
        CHECK(result == RKPK_OK);
        CHECK(stopping.paths == Paths({"/a.txt", "/b.txt"}));
    }
    CHECK(host.allocator.live_allocations(RKPK_MEMORY_TAG_LIST) == 0);
}

TEST_CASE("list leaves out the names of a folder that break the path rules") {
    TestHost host;
    for (const std::string_view name : {
             "good.txt",
             "a:b.txt",
             "a\\b.txt",
             "\xFF.txt",
             "half \xED\xA0\x80.txt",
             "bad:/a.txt",
             "../up.txt",
             "/slash.txt",
             "a//b.txt",
             "",
             "z.txt",
         }) {
        host.files.add("data/" + std::string(name), "");
    }
    host.files.add("data/zero" + std::string(1, '\0') + ".txt", "");
    REQUIRE(host.create() == RKPK_OK);
    host.add_folder("data");
    host.add_folder("data", "player");

    CHECK(host.list("/").paths ==
          Paths({"/good.txt", "/player/good.txt", "/player/z.txt", "/z.txt"}));
}

TEST_CASE("list leaves out a path that is too long with its start path") {
    TestHost host;
    const std::string longest(1017, 'a');
    const std::string too_long(1018, 'b');
    host.files.add("data/" + longest, "");
    host.files.add("data/" + too_long, "");
    // The start of these paths would be valid.
    host.files.add("data/" + std::string(1100, 'c'), "");
    host.files.add("mod.rkpk", make_pack({{longest, ""}, {too_long, ""}}));
    REQUIRE(host.create() == RKPK_OK);
    host.add_folder("data", "player");
    host.add_pack("mod.rkpk", RKPK_SOURCE_NO_LOOSE_FILES, "extras");

    // With the slash after it, the start path has 7 bytes.
    CHECK(host.list("/").paths == Paths({"/extras/" + longest, "/player/" + longest}));
    CHECK(host.load("player/" + longest).result == RKPK_OK);
}

// The game must see that a folder has a problem, and not a list without its files.
TEST_CASE("list gives the error of a folder that cannot be read, and no files") {
    struct Case {
        rkpk_result host;
        rkpk_result expected;
    };
    for (const auto& [failure, expected] : {
             Case{.host = RKPK_ERROR_FILE_READ, .expected = RKPK_ERROR_FILE_READ},
             Case{.host = RKPK_ERROR_OUT_OF_MEMORY, .expected = RKPK_ERROR_OUT_OF_MEMORY},
             // The host can give any value.
             Case{.host = RKPK_ERROR_BUSY, .expected = RKPK_ERROR_FILE_READ},
             Case{.host = -1, .expected = RKPK_ERROR_FILE_READ},
         }) {
        TestHost host;
        host.files.add("base.rkpk", make_pack({{"sound/a.wav", ""}}));
        host.files.add("data/sound/b.wav", "");
        host.files.fail_list("data/sound", failure);
        REQUIRE(host.create() == RKPK_OK);
        host.add_folder("data");
        host.add_pack("base.rkpk", RKPK_SOURCE_NO_LOOSE_FILES);

        CHECK(host.list("sound").result == expected);
        CHECK(host.list("sound").paths.empty());
        CHECK(host.allocator.live_allocations(RKPK_MEMORY_TAG_LIST) == 0);
        // The other folders have no problem.
        CHECK(host.list("text").result == RKPK_OK);
    }
}

TEST_CASE("list goes on when one source does not have the folder") {
    TestHost host;
    host.files.add("one/sound/a.wav", "");
    host.files.add("two/b.wav", "");
    host.files.add("three/sound/c.wav", "");
    REQUIRE(host.create() == RKPK_OK);
    host.add_folder("one");
    host.add_folder("two");
    host.add_folder("three");

    CHECK(host.list("sound").result == RKPK_OK);
    CHECK(host.list("sound").paths == Paths({"/sound/a.wav", "/sound/c.wav"}));
}

TEST_CASE("list with no memory gives an error, no files and all memory back") {
    std::size_t allowed = 0;
    for (; allowed < 100; ++allowed) {
        TestHost host;
        host.files.add("game/base.rkpk", make_pack({{"a.txt", ""}, {"b/c.txt", ""}}));
        for (const char letter : std::string_view("defghijklmnop")) {
            host.files.add("data/" + std::string(1, letter), "");
        }
        REQUIRE(host.create() == RKPK_OK);
        host.add_pack("game/base.rkpk");
        host.add_folder("data");
        const std::size_t before = host.allocator.live_allocations();
        host.allocator.fail_after(allowed);

        const Listed listed = host.list("/");
        CHECK(host.allocator.live_allocations() == before);
        CHECK(host.allocator.errors() == 0);
        if (listed.result == RKPK_OK) {
            CHECK(listed.paths.size() == 16);
            break;
        }
        CHECK(listed.result == RKPK_ERROR_OUT_OF_MEMORY);
        CHECK(listed.paths.empty());
    }
    // The text and the entries each grow at least two times.
    CHECK(allowed >= 4);
    CHECK(allowed < 100);
}

// A host that does not stop must not hide the error or fill the memory.
TEST_CASE("list keeps its error when the host goes on after a stop") {
    TestHost host;
    struct Stubborn {
        TestHost* host = nullptr;
        std::size_t stops = 0;
    };
    Stubborn stubborn{.host = &host};
    host.functions.user_data = &stubborn;
    host.functions.list = [](void* user_data, const char* /*place*/, std::size_t /*place_length*/,
                             rkpk_list_callback callback, void* callback_data) -> rkpk_result {
        auto& self = *static_cast<Stubborn*>(user_data);
        self.host->allocator.fail_after(0);
        self.stops += callback(callback_data, "a", 1) == RKPK_LIST_STOP ? 1U : 0U;
        self.host->allocator.stop_failing();
        self.stops += callback(callback_data, "b", 1) == RKPK_LIST_STOP ? 1U : 0U;
        return RKPK_ERROR_FILE_READ;
    };
    REQUIRE(host.create() == RKPK_OK);
    host.add_folder("data");

    CHECK(host.list("/").result == RKPK_ERROR_OUT_OF_MEMORY);
    CHECK(stubborn.stops == 2);
}

TEST_CASE("list reads the folder of more than one pack one time") {
    TestHost host;
    const std::string pack = make_pack({{"p.txt", ""}});
    for (const std::string_view place :
         {"game/base.rkpk", "game/patch.rkpk", "other/base.rkpk", "game/last.rkpk"}) {
        host.files.add(std::string(place), pack);
    }
    host.files.add("game/a.txt", "");
    REQUIRE(host.create() == RKPK_OK);
    host.add_pack("game/base.rkpk");
    host.add_pack("game/patch.rkpk");
    host.add_pack("other/base.rkpk");
    CHECK(host.list("/").paths ==
          Paths({"/a.txt", "/base.rkpk", "/last.rkpk", "/p.txt", "/patch.rkpk"}));
    CHECK(host.files.list_calls() == 2);

    // The same folder with another start path has other paths.
    host.add_pack("game/last.rkpk", 0, "player");
    CHECK(host.list("player/a.txt").paths.empty());
    CHECK(host.files.list_calls() == 5);
    CHECK(host.list("/").paths.size() == 10);
    CHECK(host.files.list_calls() == 8);
}

// The list is ready before the first call, so the callback can do what the game
// does with the files: load, open, read and list.
TEST_CASE("list callback can use the files of the same context") {
    TestHost host;
    host.files.add("game/base.rkpk", make_pack({{"m/a.txt", "one"}, {"m/b.txt", "two"}}));
    host.files.add("game/m/b.txt", "loose");
    REQUIRE(host.create() == RKPK_OK);
    host.add_pack("game/base.rkpk");
    struct Game {
        TestHost* host;
        std::string text;
        std::size_t listed = 0;
    };
    Game game{.host = &host, .text = {}};

    const rkpk_result result = rkpk_file_list(
        host.context, "m", 1,
        [](void* user_data, const char* path, std::size_t length) -> rkpk_list_action {
            auto& self = *static_cast<Game*>(user_data);
            const std::string_view name(path, length);
            const rkpk_file file = self.host->open(name);
            self.text += self.host->load(name).text + "=" + self.host->read(file, 0, 10).text + " ";
            CHECK(rkpk_file_close(self.host->context, file) == RKPK_OK);
            self.listed += self.host->list("m").paths.size();
            // A new file does not come into the running list.
            self.host->files.add("game/m/c.txt", "new");
            return RKPK_LIST_CONTINUE;
        },
        &game);

    CHECK(result == RKPK_OK);
    CHECK(game.text == "one=one loose=loose ");
    CHECK(game.listed == 5);
    CHECK(host.allocator.live_allocations(RKPK_MEMORY_TAG_LIST) == 0);
    CHECK(host.files.open_files() == 1);
}

TEST_CASE("list gives the host the place of the folder") {
    struct Case {
        std::string_view pack;
        std::string_view path;
        std::string_view place;
    };
    for (const auto& [pack, path, place] : {
             Case{.pack = "game/base.rkpk", .path = "/", .place = "game"},
             Case{.pack = "game/base.rkpk", .path = "/a/b/", .place = "game/a/b"},
             Case{.pack = "C:\\base.rkpk", .path = "/", .place = "C:"},
             Case{.pack = "C:\\base.rkpk", .path = "a", .place = "C:/a"},
             // The working folder, and the root folder.
             Case{.pack = "base.rkpk", .path = "/", .place = ""},
             Case{.pack = "base.rkpk", .path = "a", .place = "a"},
             Case{.pack = "/base.rkpk", .path = "/", .place = "/"},
             Case{.pack = "/base.rkpk", .path = "a", .place = "/a"},
         }) {
        TestHost host;
        host.files.add(std::string(pack), make_pack({{"p.txt", ""}}));
        host.files.fail_list(std::string(place), RKPK_ERROR_OUT_OF_MEMORY);
        REQUIRE(host.create() == RKPK_OK);
        REQUIRE(host.add_pack(pack) != 0);
        CHECK(host.list(path).result == RKPK_ERROR_OUT_OF_MEMORY);
    }
    // The library adds no "/" to the place of a source, and uses all of a long one.
    const std::string longest(4096, 'p');
    TestHost host;
    host.files.add("game/data/a.txt", "");
    host.files.add(longest + "/" + std::string(1024, 'a'), "");
    REQUIRE(host.create() == RKPK_OK);
    host.add_folder("game/data/");
    host.add_folder(longest);
    CHECK(host.list("").paths == Paths({"/a.txt", "/" + std::string(1024, 'a')}));
    CHECK(host.list(std::string(1024, 'a')).result == RKPK_OK);
}

TEST_CASE("list does not call operator new") {
    TestHost host;
    host.files.add("mod.rkpk", make_pack({{"a.txt", ""}, {"b.txt", ""}}));
    REQUIRE(host.create() == RKPK_OK);
    host.add_pack("mod.rkpk", RKPK_SOURCE_NO_LOOSE_FILES, "mod");
    const std::size_t before = rakit::test::global_new_calls();
    const rkpk_list_callback callback = [](void* user_data, const char* /*path*/,
                                           std::size_t /*path_length*/) -> rkpk_list_action {
        ++*static_cast<std::size_t*>(user_data);
        return RKPK_LIST_CONTINUE;
    };
    std::size_t count = 0;
    CHECK(rkpk_file_list(host.context, "mod", 3, callback, &count) == RKPK_OK);

    CHECK(count == 2);
    CHECK(rakit::test::global_new_calls() == before);
}
