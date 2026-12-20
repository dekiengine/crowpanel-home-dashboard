#include "ha/Words.h"

#include <array>
#include <cstdint>

namespace Home
{

namespace
{
// The letters U+0100 to U+017F without their accents.
constexpr std::string_view kPlain = "AaAaAaCcCcCcCcDdDdEeEeEeEeEeGgGgGgGgHhHhIiIiIiIiIiIiJjKkkLlLlLlL"
                                    "lLlNnNnNnnNnOoOoOoOoRrRrRrSsSsSsSsTtTtTtUuUuUuUuUuUuWwYyYZzZzZzs";
static_assert(kPlain.size() == 128);

struct Other
{
    uint32_t code;
    std::string_view text;
};
constexpr std::array<Other, 14> kOthers{ {
    { 0x0218, "S" },
    { 0x0219, "s" },
    { 0x021A, "T" },
    { 0x021B, "t" },
    { 0x2010, "-" },
    { 0x2011, "-" },
    { 0x2013, "-" },
    { 0x2014, "-" },
    { 0x2018, "'" },
    { 0x2019, "'" },
    { 0x201C, "\"" },
    { 0x201D, "\"" },
    { 0x2026, "..." },
    { 0x2022, "\xC2\xB7" },
} };
}

std::string Drawable(std::string_view text)
{
    std::string out;
    size_t at = 0;
    while (at < text.size())
    {
        const auto first = static_cast<uint8_t>(text[at]);
        const size_t length = first < 0x80 ? 1 : first < 0xE0 ? 2 : first < 0xF0 ? 3 : 4;
        uint32_t code = length == 1 ? first : first & (0x7F >> length);
        for (size_t i = 1; i < length && at + i < text.size(); ++i)
        {
            code = (code << 6) | (static_cast<uint8_t>(text[at + i]) & 0x3F);
        }
        const std::string_view letter = text.substr(at, length);
        at += length;
        if (code < 0x100)
        {
            // Control characters are left out
            if ((code >= 0x20 && code < 0x7F) || code >= 0xA0)
            {
                out += letter;
            }
            continue;
        }
        if (code < 0x180)
        {
            out += kPlain[code - 0x100];
            continue;
        }
        for (const Other& other : kOthers)
        {
            if (other.code == code)
            {
                out += other.text;
            }
        }
    }
    // What was left out leaves its spaces
    const size_t from = out.find_first_not_of(' ');
    const size_t to = out.find_last_not_of(' ');
    return from == std::string::npos ? std::string() : out.substr(from, to - from + 1);
}

}
