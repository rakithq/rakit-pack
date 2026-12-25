// Tests of the path rules: a text goes in, and is accepted or refused.
#include "core/error.hpp"
#include "core/path.hpp"
#include "rakit_test.hpp"

#include <expected>
#include <string>
#include <string_view>

using rakit::pack::check_folder_path;
using rakit::pack::check_path;
using rakit::pack::Error;
using rakit::pack::remove_start_path;

namespace {

// True when the rules refuse `path`, with and without a "/" at the start.
bool is_refused(std::string_view path) {
    const std::string with_slash = "/" + std::string(path);
    const std::expected<std::string_view, Error> plain = check_path(path);
    const std::expected<std::string_view, Error> slash = check_path(with_slash);
    return !plain && plain.error() == Error::invalid_path && !slash &&
           slash.error() == Error::invalid_path;
}

// True when the rules accept `path`, with and without a "/" at the start, and
// give it with no "/" at the start.
bool is_accepted(std::string_view path) {
    const std::string with_slash = "/" + std::string(path);
    const std::expected<std::string_view, Error> plain = check_path(path);
    const std::expected<std::string_view, Error> slash = check_path(with_slash);
    return plain && *plain == path && slash && *slash == path;
}

// True when the rules accept `start_path` and give it as `expected`.
bool is_start_path(std::string_view start_path, std::string_view expected) {
    const std::expected<std::string_view, Error> checked = check_folder_path(start_path);
    return checked && *checked == expected;
}

bool is_refused_start_path(std::string_view start_path) {
    const std::expected<std::string_view, Error> checked = check_folder_path(start_path);
    return !checked && checked.error() == Error::invalid_path;
}

} // namespace

TEST_CASE("path rules accept parts with a slash between them") {
    CHECK(is_accepted("a"));
    CHECK(is_accepted("step.wav"));
    CHECK(is_accepted("sound/step.wav"));
    CHECK(is_accepted("a/b/c/d.txt"));
    CHECK(is_accepted("with space/~!@#$%&()[]{};,'+=-_.txt"));
}

TEST_CASE("path rules accept a part with dots that is not . or ..") {
    CHECK(is_accepted(".hidden"));
    CHECK(is_accepted("..."));
    CHECK(is_accepted("a/..b"));
    CHECK(is_accepted("a../b."));
}

TEST_CASE("path rules refuse an empty path") {
    CHECK(is_refused(""));
}

TEST_CASE("path rules refuse an empty part") {
    CHECK(is_refused("/"));
    // Only one slash at the start is free.
    CHECK(!check_path("//a"));
    CHECK(is_refused("a//b"));
    CHECK(is_refused("a/"));
}

TEST_CASE("path rules refuse the part .") {
    CHECK(is_refused("."));
    CHECK(is_refused("./a"));
    CHECK(is_refused("a/./b"));
    CHECK(is_refused("a/."));
}

TEST_CASE("path rules refuse the part ..") {
    CHECK(is_refused(".."));
    CHECK(is_refused("../a"));
    CHECK(is_refused("a/../b"));
    CHECK(is_refused("a/.."));
}

TEST_CASE("path rules refuse a backslash") {
    CHECK(is_refused("\\"));
    CHECK(is_refused("a\\b"));
    CHECK(is_refused("a/..\\b"));
}

TEST_CASE("path rules refuse a colon") {
    CHECK(is_refused("C:"));
    CHECK(is_refused("C:/a"));
    CHECK(is_refused("a.txt:stream"));
}

TEST_CASE("path rules refuse a zero byte") {
    CHECK(is_refused(std::string_view("\0", 1)));
    CHECK(is_refused(std::string_view("a\0b", 3)));
    CHECK(is_refused(std::string_view("a.txt\0", 6)));
}

TEST_CASE("path rules accept UTF-8 of each length") {
    CHECK(is_accepted("menü/日本.txt"));
    // The first and the last code point of 2, 3 and 4 bytes, and the ones
    // next to the surrogates.
    CHECK(is_accepted("\xC2\x80\xDF\xBF"));
    CHECK(is_accepted("\xE0\xA0\x80\xEF\xBF\xBF"));
    CHECK(is_accepted("\xED\x9F\xBF\xEE\x80\x80"));
    CHECK(is_accepted("\xF0\x90\x80\x80\xF4\x8F\xBF\xBF"));
}

TEST_CASE("path rules refuse text that is not UTF-8") {
    // A continuation byte with no lead byte, and bytes that are never in
    // UTF-8.
    CHECK(is_refused("a\x80"));
    CHECK(is_refused("\xBF"));
    CHECK(is_refused("\xF5\x80\x80\x80"));
    CHECK(is_refused("\xFF"));
    // A form that stops too early, at the end and before another byte.
    CHECK(is_refused("\xC3"));
    CHECK(is_refused("\xC3/a"));
    CHECK(is_refused("\xE6\x97"));
    CHECK(is_refused("\xE6\x97/a"));
    CHECK(is_refused("\xF0\x9F\x98"));
    CHECK(is_refused("\xF0\x9F\x98/a"));
    // A lead byte in the place of the third and the fourth byte.
    CHECK(is_refused("\xE6\x97\xC3"));
    CHECK(is_refused("\xF0\x9F\x98\xC3"));
    // Forms that are longer than necessary: two of them hide a "/".
    CHECK(is_refused("\xC0\xAF"));
    CHECK(is_refused("\xC1\xBF"));
    CHECK(is_refused("\xE0\x80\xAF"));
    CHECK(is_refused("\xE0\x9F\xBF"));
    CHECK(is_refused("\xF0\x8F\xBF\xBF"));
    // The first and the last surrogate, and the first code point that is too
    // large.
    CHECK(is_refused("\xED\xA0\x80"));
    CHECK(is_refused("\xED\xBF\xBF"));
    CHECK(is_refused("\xF4\x90\x80\x80"));
}

TEST_CASE("path rules accept 1,024 bytes after the slash at the start and refuse more") {
    CHECK(is_accepted(std::string(1024, 'a')));
    CHECK(is_refused(std::string(1025, 'a')));
    // The limit counts bytes, not characters: 512 times 2 bytes.
    std::string text;
    for (int count = 0; count < 512; ++count) {
        text += "ü";
    }
    CHECK(is_accepted(text));
    CHECK(is_refused(text + "a"));
}

TEST_CASE("start path can have a slash at its start and at its end") {
    CHECK(is_start_path("player", "player"));
    CHECK(is_start_path("player/", "player"));
    CHECK(is_start_path("/player", "player"));
    CHECK(is_start_path("/player/", "player"));
    CHECK(is_start_path("/a/b c/d/", "a/b c/d"));
}

TEST_CASE("start path can be empty") {
    CHECK(is_start_path("", ""));
    CHECK(is_start_path(std::string_view(), ""));
    CHECK(is_start_path("/", ""));
}

TEST_CASE("start path follows the path rules") {
    // Only one slash at each end is free.
    CHECK(is_refused_start_path("//"));
    CHECK(is_refused_start_path("//player"));
    CHECK(is_refused_start_path("player//"));
    CHECK(is_refused_start_path("a//b"));
    CHECK(is_refused_start_path("."));
    CHECK(is_refused_start_path("../player/"));
    CHECK(is_refused_start_path("player\\"));
    CHECK(is_refused_start_path("C:/player"));
    CHECK(is_refused_start_path(std::string_view("player\0", 7)));
    CHECK(is_refused_start_path("player\xFF/"));
}

// The slashes at the ends do not count, as for a path.
TEST_CASE("start path has up to 1,024 bytes without the slashes at its ends") {
    const std::string longest(1024, 'a');
    CHECK(is_start_path("/" + longest + "/", longest));
    CHECK(is_refused_start_path(longest + "a"));
}

TEST_CASE("start path comes off a path only at the limit of a part") {
    CHECK(remove_start_path("player/a.txt", "player") == "a.txt");
    CHECK(remove_start_path("player/a/b.txt", "player") == "a/b.txt");
    CHECK(remove_start_path("player/a/b.txt", "player/a") == "b.txt");
    CHECK(remove_start_path("a.txt", "") == "a.txt");
    CHECK(!remove_start_path("player2/a.txt", "player"));
    CHECK(!remove_start_path("play/a.txt", "player"));
    CHECK(!remove_start_path("Player/a.txt", "player"));
    CHECK(!remove_start_path("sound/player/a.txt", "player"));
    // Nothing is left for the source.
    CHECK(!remove_start_path("player", "player"));
}
