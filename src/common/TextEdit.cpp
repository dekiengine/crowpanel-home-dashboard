#include "common/TextEdit.h"

#include <algorithm>
#include <utility>

namespace Home
{

namespace
{
bool Goes(char c)
{
    return (static_cast<unsigned char>(c) & 0xC0) == 0x80;
}

// A sentence starts at the front, and after a full stop and a space
bool StartsHere(std::string_view before)
{
    const size_t last = before.find_last_not_of(' ');
    return last == std::string_view::npos ||
           (last + 1 < before.size() && std::string_view(".!?").find(before[last]) != std::string_view::npos);
}
}

void TextEdit::Set(std::string text)
{
    m_Text = std::move(text);
    m_At = m_Text.size();
}

void TextEdit::MoveTo(size_t byte)
{
    m_At = std::min(byte, m_Text.size());
    while (m_At > 0 && m_At < m_Text.size() && Goes(m_Text[m_At]))
    {
        --m_At;
    }
}

void TextEdit::Insert(std::string_view what, size_t most)
{
    for (size_t from = 0; from < what.size() && Count(m_Text) < most;)
    {
        const size_t to = After(what, from);
        m_Text.insert(m_At, what.substr(from, to - from));
        m_At += to - from;
        from = to;
    }
}

void TextEdit::Erase()
{
    const size_t from = Before(m_Text, m_At);
    m_Text.erase(from, m_At - from);
    m_At = from;
}

void TextEdit::Follow(const std::string& now, size_t most)
{
    if (now.size() > m_Text.size() && now.starts_with(m_Text))
    {
        Insert(std::string_view(now).substr(m_Text.size()), most);
    }
    else if (now.size() < m_Text.size() && now.size() == Before(m_Text, m_Text.size()) && m_Text.starts_with(now))
    {
        Erase();
    }
    else if (now != m_Text)
    {
        Set(now);
    }
}

size_t TextEdit::After(std::string_view text, size_t byte)
{
    byte = std::min(byte + 1, text.size());
    while (byte < text.size() && Goes(text[byte]))
    {
        ++byte;
    }
    return byte;
}

size_t TextEdit::Before(std::string_view text, size_t byte)
{
    byte = std::min(byte, text.size());
    byte -= byte > 0 ? 1 : 0;
    while (byte > 0 && Goes(text[byte]))
    {
        --byte;
    }
    return byte;
}

size_t TextEdit::Count(std::string_view text)
{
    return text.size() - static_cast<size_t>(std::ranges::count_if(text, Goes));
}

void LetterCase::Start(bool capitals)
{
    m_Capitals = capitals;
    m_Case = Case::Small;
    m_Since = kTwice;
}

void LetterCase::Typed(const TextEdit& text)
{
    if (m_Case != Case::Locked)
    {
        const std::string_view before = std::string_view(text.Text()).substr(0, text.At());
        m_Case = m_Capitals && StartsHere(before) ? Case::Once : Case::Small;
    }
    // A letter between two taps: they are not one
    m_Since = kTwice;
}

void LetterCase::Press()
{
    if (m_Case == Case::Locked)
    {
        m_Case = Case::Small;
        m_Since = kTwice;
        return;
    }
    m_Case = m_Since < kTwice ? Case::Locked : m_Case == Case::Once ? Case::Small : Case::Once;
    m_Since = 0.0f;
}

}
