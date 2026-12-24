// Tests of the texts of the tool: names from the operating system and names on
// the terminal.
#include "rakit_test.hpp"
#include "text.hpp"

#include <string>
#include <string_view>

using rakit::pack::tool::printable;
using rakit::pack::tool::utf8_from_utf16;

TEST_CASE("text from UTF-16 has the same characters in UTF-8") {
    CHECK(utf8_from_utf16(u"").empty());
    CHECK(utf8_from_utf16(u"menü/日本.txt") == "menü/日本.txt");
    // The first and the last code point of 1, 2, 3 and 4 bytes.
    CHECK(utf8_from_utf16(u"\u007F\u0080߿ࠀ￿") ==
          "\x7F\xC2\x80\xDF\xBF\xE0\xA0\x80\xEF\xBF\xBF");
    CHECK(utf8_from_utf16(u"\U00010000\U0010FFFF") == "\xF0\x90\x80\x80\xF4\x8F\xBF\xBF");
}

TEST_CASE("text from UTF-16 with half of a surrogate pair is not valid UTF-8") {
    const std::u16string high{u'a', char16_t{0xD800}, u'b'};
    CHECK(utf8_from_utf16(high) == "a\xED\xA0\x80"
                                   "b");
    const std::u16string low{char16_t{0xDFFF}, char16_t{0xD800}};
    CHECK(utf8_from_utf16(low) == "\xED\xBF\xBF\xED\xA0\x80");
}

TEST_CASE("text for the terminal shows control characters and broken UTF-8 as numbers") {
    CHECK(printable("menü/日本 a.txt") == "menü/日本 a.txt");
    CHECK(printable("a\x1B[31m\n\x7F") == "a\\x1B[31m\\x0A\\x7F");
    CHECK(printable("a\xFF\xC3") == "a\\xFF\\xC3");
    // U+009B starts a command on some terminals.
    CHECK(printable("\xC2\x9B"
                    "a\xC2\xA0") == "\\xC2\\x9B"
                                    "a\xC2\xA0");
}
