#pragma once

#include <array>
#include <cstddef>
#include <string_view>

namespace rakit::pack {

// The number of bytes of the UTF-8 form at the start of `text`, which is not
// empty, or 0 when there is no valid form. The limits of the second byte are
// from table 3-7 of the Unicode standard: they refuse forms that are longer
// than necessary, the UTF-16 surrogates and code points above U+10FFFF.
inline std::size_t valid_utf8_length(std::string_view text) noexcept {
    struct Form {
        unsigned char last_lead;
        unsigned char second_low;
        unsigned char second_high;
        std::size_t length;
    };
    constexpr unsigned char continuation_low = 0x80;
    constexpr unsigned char continuation_high = 0xBF;
    constexpr unsigned char ascii_last = 0x7F;
    constexpr unsigned char first_lead = 0xC2;
    // Each form takes the lead bytes after the ones of the form before it.
    constexpr auto forms = std::to_array<Form>({
        {.last_lead = 0xDF, .second_low = 0x80, .second_high = 0xBF, .length = 2},
        {.last_lead = 0xE0, .second_low = 0xA0, .second_high = 0xBF, .length = 3},
        {.last_lead = 0xEC, .second_low = 0x80, .second_high = 0xBF, .length = 3},
        {.last_lead = 0xED, .second_low = 0x80, .second_high = 0x9F, .length = 3},
        {.last_lead = 0xEF, .second_low = 0x80, .second_high = 0xBF, .length = 3},
        {.last_lead = 0xF0, .second_low = 0x90, .second_high = 0xBF, .length = 4},
        {.last_lead = 0xF3, .second_low = 0x80, .second_high = 0xBF, .length = 4},
        {.last_lead = 0xF4, .second_low = 0x80, .second_high = 0x8F, .length = 4},
    });
    const auto byte = [text](std::size_t index) noexcept {
        return static_cast<unsigned char>(text[index]);
    };
    const unsigned char lead = byte(0);
    if (lead <= ascii_last) {
        return 1;
    }
    if (lead < first_lead) {
        return 0;
    }
    for (const Form& form : forms) {
        if (lead > form.last_lead) {
            continue;
        }
        if (text.size() < form.length || byte(1) < form.second_low || byte(1) > form.second_high) {
            return 0;
        }
        for (std::size_t index = 2; index < form.length; ++index) {
            if (byte(index) < continuation_low || byte(index) > continuation_high) {
                return 0;
            }
        }
        return form.length;
    }
    return 0;
}

// True when all of `text` is valid UTF-8.
inline bool is_valid_utf8(std::string_view text) noexcept {
    while (!text.empty()) {
        const std::size_t length = valid_utf8_length(text);
        if (length == 0) {
            return false;
        }
        text.remove_prefix(length);
    }
    return true;
}

} // namespace rakit::pack
