#include "text.hpp"

#include "core/utf8.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <filesystem>
#include <string>
#include <string_view>

namespace rakit::pack::tool {
namespace {

// Adds the UTF-8 form of a code point. It takes half of a surrogate pair too,
// and then the form is not valid.
void append_utf8(std::string& text, char32_t code_point) {
    // A form has a lead byte, and then bytes with 6 bits each.
    struct Form {
        char32_t last;
        char32_t lead;
        unsigned int shift;
    };
    constexpr unsigned int bits = 6;
    constexpr char32_t mask = 0x3F;
    constexpr char32_t continuation = 0x80;
    constexpr auto forms = std::to_array<Form>({
        {.last = 0x7F, .lead = 0, .shift = 0},
        {.last = 0x7FF, .lead = 0xC0, .shift = bits},
        {.last = 0xFFFF, .lead = 0xE0, .shift = 2 * bits},
        {.last = 0x10FFFF, .lead = 0xF0, .shift = 3 * bits},
    });
    const Form& form = *std::ranges::lower_bound(forms, code_point, {}, &Form::last);
    unsigned int shift = form.shift;
    text += static_cast<char>(form.lead | (code_point >> shift));
    while (shift > 0) {
        shift -= bits;
        text += static_cast<char>(continuation | ((code_point >> shift) & mask));
    }
}

// True for the UTF-8 form of a control character: U+0000 to U+001F, and U+007F
// to U+009F.
bool is_control_form(std::string_view form) noexcept {
    constexpr unsigned char first_printable = 0x20;
    constexpr unsigned char delete_character = 0x7F;
    constexpr unsigned char last_control = 0x9F;
    const auto last = static_cast<unsigned char>(form.back());
    if (form.size() == 1) {
        return last < first_printable || last == delete_character;
    }
    return form.size() == 2 && form.front() == '\xC2' && last <= last_control;
}

} // namespace

std::string utf8_from_utf16(std::u16string_view text) {
    // A code point above U+FFFF is a high surrogate and then a low one, with 10
    // bits each.
    constexpr char32_t first_high = 0xD800;
    constexpr char32_t first_low = 0xDC00;
    constexpr char32_t last_low = 0xDFFF;
    constexpr char32_t first_of_pairs = 0x10000;
    constexpr unsigned int low_bits = 10;
    std::string result;
    for (std::size_t index = 0; index < text.size(); ++index) {
        char32_t code_point = text[index];
        if (code_point >= first_high && code_point < first_low && index + 1 < text.size()) {
            const char32_t low = text[index + 1];
            if (low >= first_low && low <= last_low) {
                code_point =
                    first_of_pairs + ((code_point - first_high) << low_bits) + (low - first_low);
                ++index;
            }
        }
        append_utf8(result, code_point);
    }
    return result;
}

std::string to_utf8(const std::filesystem::path& path) {
#ifdef _WIN32
    const std::wstring& name = path.native();
    return utf8_from_utf16(std::u16string(name.begin(), name.end()));
#else
    return path.native();
#endif
}

std::filesystem::path to_path(std::string_view text) {
    return {std::u8string(text.begin(), text.end())};
}

std::string file_count_text(std::size_t count) {
    return std::to_string(count) + (count == 1 ? " file" : " files");
}

std::string ascii_lowercase(std::string_view text) {
    std::string result(text);
    for (char& character : result) {
        if (character >= 'A' && character <= 'Z') {
            character = static_cast<char>(character - 'A' + 'a');
        }
    }
    return result;
}

std::string printable(std::string_view text) {
    constexpr std::string_view digits = "0123456789ABCDEF";
    constexpr unsigned int digit_count = 16;
    std::string result;
    while (!text.empty()) {
        const std::size_t length = valid_utf8_length(text);
        const std::string_view form = text.substr(0, length == 0 ? 1 : length);
        if (length == 0 || is_control_form(form)) {
            for (const char character : form) {
                const unsigned int byte = static_cast<unsigned char>(character);
                result += "\\x";
                result += digits[byte / digit_count];
                result += digits[byte % digit_count];
            }
        } else {
            result += form;
        }
        text.remove_prefix(form.size());
    }
    return result;
}

} // namespace rakit::pack::tool
