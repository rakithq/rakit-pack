// Tests of the lookup callback: which places the library tells the host about, and
// when.
#include "global_new_counter.hpp"
#include "made_pack.hpp"
#include "rakit_pack.h"
#include "rakit_test.hpp"
#include "test_host.hpp"

#include <cstddef>
#include <string>
#include <utility>
#include <vector>

using rakit::test::make_pack;
using rakit::test::TestHost;

namespace {

// Each call of the lookup callback as "PATH > PLACE".
using Calls = std::vector<std::string>;

// Keeps all calls of the lookup callback of a host.
class Lookups {
  public:
    // Call it before the host makes its context.
    explicit Lookups(TestHost& host) : host_(&host) {
        host.desc.lookup = rkpk_lookup{.user_data = this, .callback = &Lookups::add};
    }

    // The calls since the last take().
    [[nodiscard]] Calls take() { return std::exchange(calls_, {}); }
    // The number of opens of the host before the last call.
    [[nodiscard]] std::size_t opens_before() const noexcept { return opens_before_; }

  private:
    static void add(void* user_data, const char* path, std::size_t path_length, const char* place,
                    std::size_t place_length) noexcept {
        auto& self = *static_cast<Lookups*>(user_data);
        self.calls_.push_back(std::string(path, path_length) + " > " +
                              std::string(place, place_length));
        self.opens_before_ = self.host_->files.open_calls();
    }

    TestHost* host_;
    Calls calls_;
    std::size_t opens_before_ = 0;
};

} // namespace

TEST_CASE("lookup callback gets the path and the place before the open") {
    TestHost host;
    Lookups lookups(host);
    host.files.add("data/text/a.txt", "folder");
    REQUIRE(host.create() == RKPK_OK);
    host.add_folder("data");

    CHECK(host.load("text/a.txt").text == "folder");
    CHECK(lookups.take() == Calls{"text/a.txt > data/text/a.txt"});
    CHECK(lookups.opens_before() == 0);
}

TEST_CASE("lookup callback gets the path exactly as the host gave it") {
    TestHost host;
    Lookups lookups(host);
    host.files.add("mod/a.txt", "mod");
    REQUIRE(host.create() == RKPK_OK);
    host.add_folder("mod", "player");

    CHECK(host.load("/player/a.txt").text == "mod");
    CHECK(lookups.take() == Calls{"/player/a.txt > mod/a.txt"});
    CHECK(host.load("player/a.txt").text == "mod");
    CHECK(lookups.take() == Calls{"player/a.txt > mod/a.txt"});
}

TEST_CASE("lookup callback gets a call for an open too") {
    TestHost host;
    Lookups lookups(host);
    host.files.add("data/a.txt", "folder");
    REQUIRE(host.create() == RKPK_OK);
    host.add_folder("data");

    const rkpk_file file = host.open("/a.txt");
    CHECK(lookups.take() == Calls{"/a.txt > data/a.txt"});
    // The file is open already, so there is no search.
    CHECK(host.read(file, 0, 10).text == "folder");
    CHECK(rkpk_file_close(host.context, file) == RKPK_OK);
    CHECK(lookups.take().empty());
}

TEST_CASE("lookup callback gets each place that the search tries, the last source first") {
    TestHost host;
    Lookups lookups(host);
    host.files.add("game/base.rkpk", make_pack({{"a.txt", "pack"}}));
    host.files.add("game/patch.rkpk", make_pack({{"b.txt", "patch"}}));
    REQUIRE(host.create() == RKPK_OK);
    host.add_folder("data");
    host.add_pack("game/base.rkpk");
    host.add_folder("other", "player");
    host.add_folder("mods/");
    host.add_pack("game/patch.rkpk");
    // The host opened the packs, but no search looked for them.
    CHECK(lookups.take().empty());

    CHECK(host.load("missing.txt").result == RKPK_ERROR_NOT_FOUND);
    // The two packs have one folder, so there is one try. The folder with another
    // start path has no part in the search.
    CHECK(lookups.take() ==
          (Calls{"missing.txt > game/missing.txt", "missing.txt > mods/missing.txt",
                 "missing.txt > data/missing.txt"}));
    // The search ends at the first pack, before the first folder.
    CHECK(host.load("a.txt").text == "pack");
    CHECK(lookups.take() == (Calls{"a.txt > game/a.txt", "a.txt > mods/a.txt"}));
}

TEST_CASE("lookup callback gets no call for a pack with the no loose files flag") {
    TestHost host;
    Lookups lookups(host);
    host.files.add("game/base.rkpk", make_pack({{"a.txt", "pack"}}));
    REQUIRE(host.create() == RKPK_OK);
    host.add_pack("game/base.rkpk", RKPK_SOURCE_NO_LOOSE_FILES);

    CHECK(host.load("a.txt").text == "pack");
    CHECK(host.load("missing.txt").result == RKPK_ERROR_NOT_FOUND);
    CHECK(lookups.take().empty());
}

TEST_CASE("lookup callback gets no call for a path that breaks the path rules") {
    TestHost host;
    Lookups lookups(host);
    REQUIRE(host.create() == RKPK_OK);
    host.add_folder("data");

    CHECK(host.load("../a.txt").result == RKPK_ERROR_INVALID_PATH);
    CHECK(host.load("").result == RKPK_ERROR_INVALID_PATH);
    CHECK(lookups.take().empty());
}

TEST_CASE("lookup callback gets no call from a list") {
    TestHost host;
    Lookups lookups(host);
    host.files.add("data/a.txt", "folder");
    REQUIRE(host.create() == RKPK_OK);
    host.add_folder("data");

    CHECK(host.list("/").paths == std::vector<std::string>{"/a.txt"});
    CHECK(lookups.take().empty());
}

TEST_CASE("search with a lookup callback makes no allocation") {
    TestHost host;
    std::size_t calls = 0;
    host.desc.lookup = rkpk_lookup{
        .user_data = &calls,
        .callback = [](void* user_data, const char* /*path*/, std::size_t /*path_length*/,
                       const char* /*place*/,
                       std::size_t /*place_length*/) { ++*static_cast<std::size_t*>(user_data); },
    };
    host.files.add("game/base.rkpk", make_pack({{"a.txt", ""}}));
    REQUIRE(host.create() == RKPK_OK);
    host.add_pack("game/base.rkpk");
    host.add_folder("data", "mod");
    const std::size_t library = host.allocator.total_allocations();
    const std::size_t global = rakit::test::global_new_calls();

    // The places are short, so that the test host needs no memory for them.
    const void* data = nullptr;
    std::size_t size = 0;
    CHECK(rkpk_file_load(host.context, "a.txt", 5, &data, &size) == RKPK_OK);
    CHECK(rkpk_file_load(host.context, "mod/b.txt", 9, &data, &size) == RKPK_ERROR_NOT_FOUND);
    CHECK(calls == 3);
    CHECK(host.allocator.total_allocations() == library);
    CHECK(rakit::test::global_new_calls() == global);
}
