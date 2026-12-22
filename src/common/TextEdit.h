#pragma once

// A line of text somebody types, with the place they type at, and when the
// letters are capitals: as a phone's keyboard has both.

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

namespace Home
{

// Characters are UTF-8: "á" is one of them, and two bytes.
class TextEdit
{
public:
    // The place is at its end.
    void Set(std::string text);
    const std::string& Text() const { return m_Text; }
    // In bytes
    size_t At() const { return m_At; }
    void MoveTo(size_t byte);
    void Insert(std::string_view what, size_t most);
    // The character before the place
    void Erase();
    // Somebody typed `now` on another keyboard, which knows only the end: what
    // it added or took goes to the place instead.
    void Follow(const std::string& now, size_t most);

    // The next character's start, and the one's before, from `byte`
    static size_t After(std::string_view text, size_t byte);
    static size_t Before(std::string_view text, size_t byte);
    static size_t Count(std::string_view text);

private:
    std::string m_Text;
    size_t m_At = 0;
};

class LetterCase
{
public:
    enum class Case : uint8_t
    {
        Small,
        // The next letter only
        Once,
        // Until it is let go
        Locked,
    };

    // `capitals`: a sentence starts with one by itself.
    void Start(bool capitals);
    // The text or the place in it is another now
    void Typed(const TextEdit& text);
    // The key: once for one letter, twice quickly for all of them
    void Press();
    void Update(float seconds) { m_Since += seconds; }
    Case Now() const { return m_Case; }

private:
    // Seconds between two taps that are one double tap
    static constexpr float kTwice = 0.35f;

    Case m_Case = Case::Small;
    bool m_Capitals = false;
    float m_Since = kTwice;
};

}
