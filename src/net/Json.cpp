#include "net/Json.h"

#include <charconv>
#include <cstdint>
#include <format>
#include <iterator>

namespace Home
{

namespace
{
// Deeper than anything Home Assistant sends
constexpr int kMaxDepth = 32;

void SkipSpace(std::string_view text, size_t& at)
{
    while (at < text.size() && (text[at] == ' ' || text[at] == '\t' || text[at] == '\n' || text[at] == '\r'))
    {
        ++at;
    }
}

bool SkipString(std::string_view text, size_t& at)
{
    if (at >= text.size() || text[at] != '"')
    {
        return false;
    }
    for (++at; at < text.size(); ++at)
    {
        if (text[at] == '\\')
        {
            ++at;
        }
        else if (text[at] == '"')
        {
            ++at;
            return true;
        }
    }
    return false;
}

bool SkipWord(std::string_view text, size_t& at)
{
    for (const std::string_view word : { std::string_view("true"), std::string_view("false"), std::string_view("null") })
    {
        if (text.substr(at, word.size()) == word)
        {
            at += word.size();
            return true;
        }
    }
    return false;
}

bool SkipNumber(std::string_view text, size_t& at)
{
    const size_t from = at;
    while (at < text.size() && ((text[at] >= '0' && text[at] <= '9') || text[at] == '-' || text[at] == '+' ||
                                text[at] == '.' || text[at] == 'e' || text[at] == 'E'))
    {
        ++at;
    }
    return at > from;
}

bool SkipValue(std::string_view text, size_t& at, int depth)
{
    SkipSpace(text, at);
    if (at >= text.size() || depth > kMaxDepth)
    {
        return false;
    }
    const char first = text[at];
    if (first == '"')
    {
        return SkipString(text, at);
    }
    if (first != '{' && first != '[')
    {
        return SkipWord(text, at) || SkipNumber(text, at);
    }
    const char last = first == '{' ? '}' : ']';
    ++at;
    SkipSpace(text, at);
    if (at < text.size() && text[at] == last)
    {
        ++at;
        return true;
    }
    while (at < text.size())
    {
        if (first == '{')
        {
            SkipSpace(text, at);
            if (!SkipString(text, at))
            {
                return false;
            }
            SkipSpace(text, at);
            if (at >= text.size() || text[at] != ':')
            {
                return false;
            }
            ++at;
        }
        if (!SkipValue(text, at, depth + 1))
        {
            return false;
        }
        SkipSpace(text, at);
        if (at >= text.size())
        {
            return false;
        }
        if (text[at] == last)
        {
            ++at;
            return true;
        }
        if (text[at] != ',')
        {
            return false;
        }
        ++at;
    }
    return false;
}

void AppendUtf8(std::string& out, uint32_t code)
{
    const auto tail = [&out](uint32_t bits) { out += static_cast<char>(0x80 | (bits & 0x3F)); };
    if (code < 0x80)
    {
        out += static_cast<char>(code);
    }
    else if (code < 0x800)
    {
        out += static_cast<char>(0xC0 | (code >> 6));
        tail(code);
    }
    else if (code < 0x10000)
    {
        out += static_cast<char>(0xE0 | (code >> 12));
        tail(code >> 6);
        tail(code);
    }
    else
    {
        out += static_cast<char>(0xF0 | (code >> 18));
        tail(code >> 12);
        tail(code >> 6);
        tail(code);
    }
}

// The four hex digits at `at`.
std::optional<uint32_t> Hex4(std::string_view text, size_t at)
{
    if (at + 4 > text.size())
    {
        return std::nullopt;
    }
    uint32_t code = 0;
    const auto [end, error] = std::from_chars(text.data() + at, text.data() + at + 4, code, 16);
    if (error != std::errc() || end != text.data() + at + 4)
    {
        return std::nullopt;
    }
    return code;
}
}

JsonView JsonView::Parse(std::string_view text)
{
    size_t at = 0;
    SkipSpace(text, at);
    const size_t from = at;
    if (!SkipValue(text, at, 0))
    {
        return {};
    }
    const size_t to = at;
    SkipSpace(text, at);
    return at == text.size() ? JsonView(text.substr(from, to - from)) : JsonView();
}

bool JsonView::NextItem(size_t& at, JsonView& value) const
{
    SkipSpace(m_Text, at);
    if (at < m_Text.size() && m_Text[at] == ',')
    {
        ++at;
        SkipSpace(m_Text, at);
    }
    const size_t from = at;
    if (at >= m_Text.size() || m_Text[at] == ']' || !SkipValue(m_Text, at, 0))
    {
        return false;
    }
    value = JsonView(m_Text.substr(from, at - from));
    return true;
}

bool JsonView::NextMember(size_t& at, JsonView& key, JsonView& value) const
{
    SkipSpace(m_Text, at);
    if (at < m_Text.size() && m_Text[at] == ',')
    {
        ++at;
        SkipSpace(m_Text, at);
    }
    const size_t from = at;
    if (!SkipString(m_Text, at))
    {
        return false;
    }
    key = JsonView(m_Text.substr(from, at - from));
    SkipSpace(m_Text, at);
    if (at >= m_Text.size() || m_Text[at] != ':')
    {
        return false;
    }
    ++at;
    SkipSpace(m_Text, at);
    const size_t start = at;
    if (!SkipValue(m_Text, at, 0))
    {
        return false;
    }
    value = JsonView(m_Text.substr(start, at - start));
    return true;
}

JsonView JsonView::operator[](std::string_view key) const
{
    if (!IsObject())
    {
        return {};
    }
    size_t at = 1;
    JsonView name;
    JsonView value;
    while (NextMember(at, name, value))
    {
        // Compared as written: the keys asked for have nothing to escape.
        if (name.m_Text.substr(1, name.m_Text.size() - 2) == key)
        {
            return value;
        }
    }
    return {};
}

std::string JsonView::Text(std::string_view fallback) const
{
    if (!IsString())
    {
        return std::string(fallback);
    }
    const std::string_view body = m_Text.substr(1, m_Text.size() - 2);
    std::string out;
    out.reserve(body.size());
    for (size_t i = 0; i < body.size(); ++i)
    {
        if (body[i] != '\\' || i + 1 >= body.size())
        {
            out += body[i];
            continue;
        }
        const char c = body[++i];
        switch (c)
        {
        case 'n': out += '\n'; break;
        case 't': out += '\t'; break;
        case 'r': out += '\r'; break;
        case 'b': out += '\b'; break;
        case 'f': out += '\f'; break;
        case 'u':
        {
            std::optional<uint32_t> code = Hex4(body, i + 1);
            if (!code)
            {
                break;
            }
            i += 4;
            // Two halves of one character past the first 65536
            if (*code >= 0xD800 && *code < 0xDC00 && body.substr(i + 1, 2) == "\\u")
            {
                const std::optional<uint32_t> low = Hex4(body, i + 3);
                if (low && *low >= 0xDC00 && *low < 0xE000)
                {
                    code = 0x10000 + ((*code - 0xD800) << 10) + (*low - 0xDC00);
                    i += 6;
                }
            }
            AppendUtf8(out, *code);
            break;
        }
        default: out += c; break;
        }
    }
    return out;
}

std::optional<double> JsonView::Number() const
{
    if (!Valid() || !(m_Text.front() == '-' || (m_Text.front() >= '0' && m_Text.front() <= '9')))
    {
        return std::nullopt;
    }
    double value = 0.0;
    const auto [end, error] = std::from_chars(m_Text.data(), m_Text.data() + m_Text.size(), value);
    if (error != std::errc() || end != m_Text.data() + m_Text.size())
    {
        return std::nullopt;
    }
    return value;
}

bool JsonView::Bool(bool fallback) const
{
    return m_Text == "true" ? true : m_Text == "false" ? false : fallback;
}

std::string JsonQuote(std::string_view text)
{
    std::string out = "\"";
    out.reserve(text.size() + 2);
    for (const char c : text)
    {
        if (c == '"' || c == '\\')
        {
            out += '\\';
            out += c;
        }
        else if (static_cast<unsigned char>(c) < 0x20)
        {
            std::format_to(std::back_inserter(out), "\\u{:04x}", static_cast<unsigned>(static_cast<unsigned char>(c)));
        }
        else
        {
            out += c;
        }
    }
    return out + '"';
}

}
