// Tests of the search with more than one source: the order of the source list,
// start paths and loose files.
#include "global_new_counter.hpp"
#include "made_pack.hpp"
#include "rakit_pack.h"
#include "rakit_test.hpp"
#include "test_host.hpp"

#include <cstddef>
#include <string>
#include <string_view>

using rakit::test::make_pack;
using rakit::test::TestHost;

TEST_CASE("search gives the file of the last pack that has it") {
    TestHost host;
    host.files.add("base.rkpk", make_pack({{"a.txt", "base a"}, {"b.txt", "base b"}}));
    host.files.add("patch.rkpk", make_pack({{"a.txt", "patch a"}}));
    REQUIRE(host.create() == RKPK_OK);
    REQUIRE(host.add_pack("base.rkpk") != 0);
    REQUIRE(host.add_pack("patch.rkpk") != 0);

    CHECK(host.load("a.txt").text == "patch a");
    CHECK(host.load("b.txt").text == "base b");
}

TEST_CASE("search finds the files of a source only below its start path") {
    TestHost host;
    host.files.add("mod/a.txt", "folder");
    host.files.add("mod.rkpk", make_pack({{"a.txt", "pack"}}));
    REQUIRE(host.create() == RKPK_OK);
    REQUIRE(host.add_folder("mod", "player") != 0);
    REQUIRE(host.add_pack("mod.rkpk", 0, "extra/pack") != 0);

    CHECK(host.load("player/a.txt").text == "folder");
    CHECK(host.load("/extra/pack/a.txt").text == "pack");
    CHECK(host.load("a.txt").result == RKPK_ERROR_NOT_FOUND);
}

TEST_CASE("search takes a start path only at the limit of a part") {
    TestHost host;
    host.files.add("mod/a.txt", "mod");
    host.files.add("mod/2/a.txt", "wrong");
    host.files.add("mod.rkpk", make_pack({{"b.txt", "pack"}}));
    REQUIRE(host.create() == RKPK_OK);
    host.add_folder("mod", "player");
    host.add_pack("mod.rkpk", RKPK_SOURCE_NO_LOOSE_FILES, "player");
    const std::size_t opens = host.files.open_calls();

    CHECK(host.load("player2/a.txt").result == RKPK_ERROR_NOT_FOUND);
    CHECK(host.load("player2/b.txt").result == RKPK_ERROR_NOT_FOUND);
    CHECK(host.load("play/a.txt").result == RKPK_ERROR_NOT_FOUND);
    CHECK(host.load("Player/a.txt").result == RKPK_ERROR_NOT_FOUND);
    // Nothing is left of this path for the source.
    CHECK(host.load("player").result == RKPK_ERROR_NOT_FOUND);
    // The sources took no part, so the host saw no call.
    CHECK(host.files.open_calls() == opens);
    CHECK(host.load("player/a.txt").text == "mod");
    CHECK(host.load("player/b.txt").text == "pack");
}

TEST_CASE("search takes each form of a start path as the same one") {
    for (const std::string_view start_path : {"player", "player/", "/player", "/player/"}) {
        TestHost host;
        host.files.add("mod/a.txt", "mod");
        REQUIRE(host.create() == RKPK_OK);
        REQUIRE(host.add_folder("mod", start_path) != 0);
        CHECK(host.load("player/a.txt").text == "mod");
        CHECK(host.load("a.txt").result == RKPK_ERROR_NOT_FOUND);
    }
}

TEST_CASE("search takes null, an empty text and a slash as no start path") {
    for (const std::string_view start_path :
         {std::string_view(), std::string_view(""), std::string_view("/")}) {
        TestHost host;
        host.files.add("mod/a.txt", "mod");
        REQUIRE(host.create() == RKPK_OK);
        REQUIRE(host.add_folder("mod", start_path) != 0);
        CHECK(host.load("a.txt").text == "mod");
    }
}

TEST_CASE("search keeps the files of a start path apart from the other files") {
    TestHost host;
    host.files.add("base.rkpk", make_pack({{"a.txt", "game"}, {"player/a.txt", "default"}}));
    host.files.add("mod/a.txt", "player");
    REQUIRE(host.create() == RKPK_OK);
    host.add_pack("base.rkpk");
    const rkpk_source mod = host.add_folder("mod", "player");

    CHECK(host.load("a.txt").text == "game");
    CHECK(host.load("player/a.txt").text == "player");
    CHECK(rkpk_source_remove(host.context, mod) == RKPK_OK);
    CHECK(host.load("player/a.txt").text == "default");
}

TEST_CASE("loose file in the folder of a pack wins over the pack") {
    TestHost host;
    host.files.add("game/base.rkpk", make_pack({{"a.txt", "pack a"}, {"b/c.txt", "pack c"}}));
    host.files.add("game/b/c.txt", "loose c");
    host.files.add("game/new.txt", "loose new");
    REQUIRE(host.create() == RKPK_OK);
    host.add_pack("game/base.rkpk");

    CHECK(host.load("a.txt").text == "pack a");
    CHECK(host.load("b/c.txt").text == "loose c");
    CHECK(host.load("new.txt").text == "loose new");
}

TEST_CASE("pack with the no loose files flag has only its own files") {
    TestHost host;
    host.files.add("game/base.rkpk", make_pack({{"a.txt", "pack a"}}));
    host.files.add("game/a.txt", "loose a");
    host.files.add("game/new.txt", "loose new");
    REQUIRE(host.create() == RKPK_OK);
    host.add_pack("game/base.rkpk", RKPK_SOURCE_NO_LOOSE_FILES);
    const std::size_t opens = host.files.open_calls();

    CHECK(host.load("a.txt").text == "pack a");
    CHECK(host.load("new.txt").result == RKPK_ERROR_NOT_FOUND);
    CHECK(host.files.open_calls() == opens);
}

// The folder is the text before the last "/" or "\", and the library puts a "/"
// after it, as for a folder source.
TEST_CASE("loose file is in the folder that contains the pack") {
    struct Case {
        std::string_view pack;
        std::string_view loose;
    };
    for (const auto& [pack, loose] : {
             Case{.pack = "game/data/base.rkpk", .loose = "game/data/b/a.txt"},
             Case{.pack = "game\\base.rkpk", .loose = "game/b/a.txt"},
             Case{.pack = "game/data\\base.rkpk", .loose = "game/data/b/a.txt"},
             Case{.pack = "C:\\game/base.rkpk", .loose = "C:\\game/b/a.txt"},
             Case{.pack = "C:\\base.rkpk", .loose = "C:/b/a.txt"},
             // The working folder.
             Case{.pack = "base.rkpk", .loose = "b/a.txt"},
             Case{.pack = "./base.rkpk", .loose = "./b/a.txt"},
             // The root folder is not the working folder.
             Case{.pack = "/base.rkpk", .loose = "/b/a.txt"},
             Case{.pack = "\\base.rkpk", .loose = "/b/a.txt"},
         }) {
        TestHost host;
        host.files.add(std::string(pack), make_pack({{"b/a.txt", "pack"}}));
        host.files.add(std::string(loose), "loose");
        REQUIRE(host.create() == RKPK_OK);
        REQUIRE(host.add_pack(pack) != 0);
        CHECK(host.load("b/a.txt").text == "loose");
        CHECK(host.files.last_place() == loose);
    }
}

TEST_CASE("loose file has no start path in its place") {
    TestHost host;
    host.files.add("mod/base.rkpk", make_pack({{"a.txt", "pack"}}));
    host.files.add("mod/a.txt", "loose");
    host.files.add("mod/player/a.txt", "wrong");
    REQUIRE(host.create() == RKPK_OK);
    host.add_pack("mod/base.rkpk", 0, "player");

    CHECK(host.load("player/a.txt").text == "loose");
    CHECK(host.load("a.txt").result == RKPK_ERROR_NOT_FOUND);
}

TEST_CASE("search tries a loose file one time for the packs of one folder") {
    TestHost host;
    const std::string pack = make_pack({{"a.txt", "pack"}});
    host.files.add("game/base.rkpk", pack);
    host.files.add("game\\patch.rkpk", pack);
    host.files.add("game/last.rkpk", pack);
    REQUIRE(host.create() == RKPK_OK);
    host.add_pack("game/base.rkpk");
    host.add_pack("game\\patch.rkpk");
    host.add_pack("game/last.rkpk");
    const std::size_t opens = host.files.open_calls();

    CHECK(host.load("missing.txt").result == RKPK_ERROR_NOT_FOUND);
    CHECK(host.files.open_calls() == opens + 1);
    CHECK(host.files.last_place() == "game/missing.txt");
}

// A source between two packs of one folder shows for which pack the search tries
// the loose file.
TEST_CASE("search tries the loose file of one folder for the later pack") {
    TestHost host;
    host.files.add("game/base.rkpk", make_pack({{"a.txt", "base"}}));
    host.files.add("game/patch.rkpk", make_pack({{"b.txt", "patch"}}));
    host.files.add("between/a.txt", "between");
    host.files.add("game/a.txt", "loose");
    REQUIRE(host.create() == RKPK_OK);
    host.add_pack("game/base.rkpk");
    host.add_folder("between");
    const rkpk_source patch = host.add_pack("game/patch.rkpk");
    CHECK(host.load("a.txt").text == "loose");

    // Without the later pack, the loose file is there for the earlier one.
    CHECK(rkpk_source_remove(host.context, patch) == RKPK_OK);
    CHECK(host.load("a.txt").text == "between");
    CHECK(host.load("b.txt").result == RKPK_ERROR_NOT_FOUND);
    host.files.add("game/c.txt", "loose c");
    CHECK(host.load("c.txt").text == "loose c");
}

TEST_CASE("search tries the loose files of each folder and each start path") {
    TestHost host;
    const std::string pack = make_pack({{"p.txt", "pack"}});
    host.files.add("one/base.rkpk", pack);
    host.files.add("two/base.rkpk", pack);
    host.files.add("base.rkpk", pack);
    host.files.add("/base.rkpk", pack);
    REQUIRE(host.create() == RKPK_OK);
    host.add_pack("one/base.rkpk");
    host.add_pack("two/base.rkpk");
    host.add_pack("base.rkpk");
    host.add_pack("/base.rkpk");
    // The same folder with another start path: another loose file.
    host.add_pack("one/base.rkpk", 0, "player");
    std::size_t opens = host.files.open_calls();

    CHECK(host.load("missing.txt").result == RKPK_ERROR_NOT_FOUND);
    CHECK(host.files.open_calls() == opens + 4);
    opens = host.files.open_calls();
    CHECK(host.load("player/missing.txt").result == RKPK_ERROR_NOT_FOUND);
    CHECK(host.files.open_calls() == opens + 5);
    host.files.add("one/player/a.txt", "one");
    CHECK(host.load("player/a.txt").text == "one");
}

TEST_CASE("search tries the loose file for an earlier pack when the later one has no loose files") {
    TestHost host;
    host.files.add("game/base.rkpk", make_pack({{"a.txt", "base"}, {"b.txt", "base b"}}));
    host.files.add("game/patch.rkpk", make_pack({{"a.txt", "patch"}}));
    host.files.add("game/a.txt", "loose");
    host.files.add("game/b.txt", "loose b");
    REQUIRE(host.create() == RKPK_OK);
    host.add_pack("game/base.rkpk");
    host.add_pack("game/patch.rkpk", RKPK_SOURCE_NO_LOOSE_FILES);

    CHECK(host.load("a.txt").text == "patch");
    CHECK(host.load("b.txt").text == "loose b");
}

// Only packs share a try: a folder source is not the folder of a pack.
TEST_CASE("search tries a folder source and the folder of a pack each time") {
    TestHost host;
    host.files.add("game/base.rkpk", make_pack({{"a.txt", "pack"}}));
    REQUIRE(host.create() == RKPK_OK);
    host.add_folder("game");
    host.add_pack("game/base.rkpk");
    host.add_folder("game");
    host.add_folder("game");
    const std::size_t opens = host.files.open_calls();

    CHECK(host.load("missing.txt").result == RKPK_ERROR_NOT_FOUND);
    CHECK(host.files.open_calls() == opens + 4);
}

TEST_CASE("loose file that cannot be read stops the search") {
    TestHost host;
    host.files.add("game/base.rkpk", make_pack({{"a.txt", "pack"}, {"b.txt", "pack"}}));
    host.files.fail_open("game/a.txt", RKPK_ERROR_FILE_READ);
    host.files.add("game/b.txt", "loose");
    host.files.fail_read("game/b.txt", RKPK_ERROR_FILE_READ);
    REQUIRE(host.create() == RKPK_OK);
    host.add_pack("game/base.rkpk");

    CHECK(host.load("a.txt").result == RKPK_ERROR_FILE_READ);
    CHECK(host.load("b.txt").result == RKPK_ERROR_FILE_READ);
    host.files.fail_open("game/a.txt", RKPK_ERROR_OUT_OF_MEMORY);
    CHECK(host.load("a.txt").result == RKPK_ERROR_OUT_OF_MEMORY);
    // The file functions give this for a folder at the path, too.
    host.files.fail_open("game/a.txt", RKPK_ERROR_NOT_FOUND);
    CHECK(host.load("a.txt").text == "pack");
    CHECK(host.allocator.live_allocations(RKPK_MEMORY_TAG_FILE) == 0);
    CHECK(host.files.open_files() == 1);
}

TEST_CASE("loose file with no bytes wins over the pack") {
    TestHost host;
    host.files.add("game/base.rkpk", make_pack({{"a.txt", "pack"}}));
    host.files.add("game/a.txt", "");
    REQUIRE(host.create() == RKPK_OK);
    host.add_pack("game/base.rkpk");

    CHECK(host.load("a.txt").result == RKPK_OK);
    CHECK(host.load("a.txt").text.empty());
}

TEST_CASE("search finds the next source with the file after each remove") {
    TestHost host;
    host.files.add("one.rkpk", make_pack({{"a.txt", "one"}}));
    host.files.add("two/a.txt", "two");
    host.files.add("three.rkpk", make_pack({{"b.txt", "three"}}));
    host.files.add("four.rkpk", make_pack({{"a.txt", "four"}}));
    REQUIRE(host.create() == RKPK_OK);
    const rkpk_source one = host.add_pack("one.rkpk");
    const rkpk_source two = host.add_folder("two");
    host.add_pack("three.rkpk");
    const rkpk_source four = host.add_pack("four.rkpk");
    const void* data = nullptr;
    std::size_t size = 0;
    REQUIRE(rkpk_file_load(host.context, "a.txt", 5, &data, &size) == RKPK_OK);

    CHECK(rkpk_source_remove(host.context, four) == RKPK_OK);
    CHECK(host.load("a.txt").text == "two");
    CHECK(rkpk_source_remove(host.context, two) == RKPK_OK);
    CHECK(host.load("a.txt").text == "one");
    CHECK(rkpk_source_remove(host.context, one) == RKPK_OK);
    CHECK(host.load("a.txt").result == RKPK_ERROR_NOT_FOUND);
    // The game still has the bytes from the first pack that it removed.
    CHECK(std::string_view(static_cast<const char*>(data), size) == "four");
    CHECK(rkpk_file_release(host.context, data, size) == RKPK_OK);
    CHECK(host.allocator.errors() == 0);
}

TEST_CASE("search in many sources makes no allocation") {
    TestHost host;
    const std::string pack = make_pack({{"a.txt", "pack"}});
    host.files.add("game/base.rkpk", pack);
    host.files.add("game/patch.rkpk", pack);
    host.files.add("game/empty.txt", "");
    host.files.add("game/loose.txt", "loose");
    REQUIRE(host.create() == RKPK_OK);
    host.add_pack("game/base.rkpk");
    host.add_folder("data", "player");
    host.add_pack("game/patch.rkpk", 0, "player");
    host.add_pack("game/patch.rkpk");
    const std::size_t library = host.allocator.total_allocations();

    CHECK(host.load("missing.txt").result == RKPK_ERROR_NOT_FOUND);
    CHECK(host.load("player/missing.txt").result == RKPK_ERROR_NOT_FOUND);
    // An empty loose file shows a search that finds something and needs no
    // memory for the bytes.
    CHECK(host.load("empty.txt").result == RKPK_OK);
    CHECK(host.allocator.total_allocations() == library);
    // One allocation for the bytes, and none for the search.
    CHECK(host.load("loose.txt").text == "loose");
    CHECK(host.allocator.total_allocations() == library + 1);
    CHECK(host.load("player/a.txt").text == "pack");
    CHECK(host.allocator.total_allocations() == library + 2);
}

TEST_CASE("search takes the longest path in the folder of a pack with the longest place") {
    TestHost host;
    // The place of the pack has 4,096 bytes, and its folder 4,094.
    const std::string folder(4094, 'p');
    const std::string path(1024, 'a');
    host.files.add(folder + "/b", make_pack({{path, "pack"}}));
    REQUIRE(host.create() == RKPK_OK);
    REQUIRE(host.add_pack(folder + "/b") != 0);

    CHECK(host.load("/" + path).text == "pack");
    CHECK(host.files.last_place() == folder + "/" + path);
    host.files.add(folder + "/" + path, "loose");
    CHECK(host.load("/" + path).text == "loose");
}

TEST_CASE("search takes the longest path with its start path") {
    TestHost host;
    host.files.add("mod/a", "mod");
    REQUIRE(host.create() == RKPK_OK);
    const std::string start_path(1022, 's');
    REQUIRE(host.add_folder("mod", start_path) != 0);
    // No path is long enough to be below this one.
    REQUIRE(host.add_folder("mod", std::string(1024, 's')) != 0);

    CHECK(host.load("/" + start_path + "/a").text == "mod");
    CHECK(host.load(start_path + "/aa").result == RKPK_ERROR_INVALID_PATH);
}

TEST_CASE("loose files and start paths do not call operator new") {
    TestHost host;
    host.files.add("mod.rkpk", make_pack({{"a.txt", "pack"}}));
    host.files.add("b.txt", "loose");
    REQUIRE(host.create() == RKPK_OK);
    const std::size_t before = rakit::test::global_new_calls();
    const rkpk_source source = host.add_pack("mod.rkpk", 0, "mod");
    const void* data = nullptr;
    std::size_t size = 0;
    for (const std::string_view path : {"mod/a.txt", "mod/b.txt"}) {
        CHECK(rkpk_file_load(host.context, path.data(), path.size(), &data, &size) == RKPK_OK);
        CHECK(rkpk_file_release(host.context, data, size) == RKPK_OK);
    }
    CHECK(rkpk_source_remove(host.context, source) == RKPK_OK);
    CHECK(rakit::test::global_new_calls() == before);
}
