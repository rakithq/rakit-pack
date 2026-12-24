#include "rakit_pack.h"
#include "rakit_test.hpp"
#include "test_host.hpp"

#include <cstddef>
#include <cstdint>

using rakit::test::TestHost;

namespace {

// Creates a context from the description of `host`, which must fail and give
// a null context.
rkpk_result create_fails_with(TestHost& host) {
    int marker = 0;
    auto* context = reinterpret_cast<rkpk_context*>(&marker);
    const rkpk_result result = rkpk_context_create(&host.desc, &context);
    CHECK(context == nullptr);
    CHECK(host.allocator.live_allocations() == 0);
    return result;
}

} // namespace

TEST_CASE("context create gives a context, and destroy gives all memory back") {
    TestHost host;

    REQUIRE(host.create() == RKPK_OK);
    REQUIRE(host.context != nullptr);
    CHECK(host.allocator.live_allocations(RKPK_MEMORY_TAG_CONTEXT) == 1);

    CHECK(rkpk_context_destroy(host.context) == RKPK_OK);
    host.context = nullptr;
    CHECK(host.allocator.live_allocations() == 0);
    CHECK(host.allocator.errors() == 0);
}

TEST_CASE("context destroy takes null") {
    CHECK(rkpk_context_destroy(nullptr) == RKPK_OK);
}

TEST_CASE("context destroy gives the memory of the sources back") {
    TestHost host;
    REQUIRE(host.create() == RKPK_OK);
    for (int count = 0; count < 20; ++count) {
        CHECK(host.add_folder("data") != 0);
    }
    CHECK(host.allocator.live_allocations(RKPK_MEMORY_TAG_SOURCE) > 0);

    host.destroy();
    CHECK(host.allocator.live_allocations() == 0);
    CHECK(host.allocator.errors() == 0);
}

TEST_CASE("context create rejects a null description and a null output") {
    TestHost host;
    int marker = 0;
    auto* context = reinterpret_cast<rkpk_context*>(&marker);

    CHECK(rkpk_context_create(nullptr, &context) == RKPK_ERROR_INVALID_ARGUMENT);
    CHECK(context == nullptr);
    CHECK(rkpk_context_create(&host.desc, nullptr) == RKPK_ERROR_INVALID_ARGUMENT);
}

TEST_CASE("context create rejects a wrong struct size") {
    TestHost host;
    for (const std::size_t size : {
             std::size_t{0},
             std::size_t{4},
             sizeof(rkpk_context_desc) - 1,
             sizeof(rkpk_context_desc) + 1,
         }) {
        host.desc.struct_size = static_cast<std::uint32_t>(size);
        CHECK(create_fails_with(host) == RKPK_ERROR_INVALID_STRUCT_SIZE);
    }
}

TEST_CASE("context create rejects a wrong version") {
    TestHost host;
    host.desc.version = RKPK_MAKE_VERSION(RKPK_VERSION_MAJOR, RKPK_VERSION_MINOR + 1, 0);
    CHECK(create_fails_with(host) == RKPK_ERROR_VERSION_MISMATCH);
    host.desc.version = RKPK_MAKE_VERSION(RKPK_VERSION_MAJOR + 1, RKPK_VERSION_MINOR, 0);
    CHECK(create_fails_with(host) == RKPK_ERROR_VERSION_MISMATCH);
    host.desc.version = 0;
    CHECK(create_fails_with(host) == RKPK_ERROR_VERSION_MISMATCH);
}

TEST_CASE("context create takes another patch version") {
    TestHost host;
    host.desc.version =
        RKPK_MAKE_VERSION(RKPK_VERSION_MAJOR, RKPK_VERSION_MINOR, RKPK_VERSION_PATCH + 1);
    CHECK(host.create() == RKPK_OK);
}

// A host of a newer version has a larger description. The version tells it
// the cause, not the size.
TEST_CASE("context create gives the version error before the size error") {
    TestHost host;
    host.desc.version = RKPK_MAKE_VERSION(RKPK_VERSION_MAJOR, RKPK_VERSION_MINOR + 1, 0);
    host.desc.struct_size = sizeof(rkpk_context_desc) + 8;
    CHECK(create_fails_with(host) == RKPK_ERROR_VERSION_MISMATCH);
}

TEST_CASE("context create rejects an allocator without a function") {
    TestHost host;
    host.desc.allocator.allocate = nullptr;
    CHECK(create_fails_with(host) == RKPK_ERROR_INVALID_ARGUMENT);
    host.desc.allocator = host.allocator.interface();
    host.desc.allocator.deallocate = nullptr;
    CHECK(create_fails_with(host) == RKPK_ERROR_INVALID_ARGUMENT);
}

TEST_CASE("context create rejects missing file functions") {
    TestHost host;
    host.desc.files = nullptr;
    CHECK(create_fails_with(host) == RKPK_ERROR_INVALID_ARGUMENT);
    host.desc.files = &host.functions;
    host.functions.open = nullptr;
    CHECK(create_fails_with(host) == RKPK_ERROR_INVALID_ARGUMENT);
    host.functions = host.files.interface();
    host.functions.read = nullptr;
    CHECK(create_fails_with(host) == RKPK_ERROR_INVALID_ARGUMENT);
    host.functions = host.files.interface();
    host.functions.close = nullptr;
    CHECK(create_fails_with(host) == RKPK_ERROR_INVALID_ARGUMENT);
}

TEST_CASE("context create rejects file functions with a wrong struct size") {
    TestHost host;
    for (const std::size_t size :
         {std::size_t{0}, sizeof(rkpk_file_functions) - 1, sizeof(rkpk_file_functions) + 1}) {
        host.functions.struct_size = static_cast<std::uint32_t>(size);
        CHECK(create_fails_with(host) == RKPK_ERROR_INVALID_STRUCT_SIZE);
    }
}

TEST_CASE("context keeps its own copy of the file functions") {
    TestHost host;
    host.files.add("data/a.txt", "text");
    REQUIRE(host.create() == RKPK_OK);
    host.functions = rkpk_file_functions{};
    host.add_folder("data");

    CHECK(host.load("a.txt").text == "text");
}

TEST_CASE("context create reports a failed allocation") {
    TestHost host;
    host.allocator.fail_after(0);
    CHECK(create_fails_with(host) == RKPK_ERROR_OUT_OF_MEMORY);
}

TEST_CASE("context create rejects memory with a wrong alignment") {
    TestHost host;
    host.allocator.misalign(true);
    CHECK(create_fails_with(host) == RKPK_ERROR_INVALID_ARGUMENT);
}

TEST_CASE("two contexts have their own sources") {
    TestHost first;
    TestHost second;
    first.files.add("data/a.txt", "first");
    REQUIRE(first.create() == RKPK_OK);
    REQUIRE(second.create() == RKPK_OK);
    first.add_folder("data");

    CHECK(first.load("a.txt").text == "first");
    CHECK(second.load("a.txt").result == RKPK_ERROR_NOT_FOUND);
}
