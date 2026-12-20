#pragma once

// Reads JSON in place. A JsonView is a piece of somebody else's text and
// allocates nothing: an answer from Home Assistant can be hundreds of
// kilobytes, and on the board a tree of small nodes would come out of the
// little internal memory the display and the Wi-Fi share.

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>

namespace Home
{

class JsonView
{
public:
    JsonView() = default;

    // The value `text` holds. Not valid when the text is not one whole JSON
    // value, or nests too deep.
    static JsonView Parse(std::string_view text);

    bool Valid() const { return !m_Text.empty(); }
    bool IsObject() const { return Valid() && m_Text.front() == '{'; }
    bool IsArray() const { return Valid() && m_Text.front() == '['; }
    bool IsString() const { return Valid() && m_Text.front() == '"'; }
    bool IsNull() const { return m_Text == "null"; }

    // The member named `key`; not valid when there is none. Looks through
    // the members in order, so keep it for small objects and few keys.
    JsonView operator[](std::string_view key) const;

    // A string's text; `fallback` for anything else.
    std::string Text(std::string_view fallback = "") const;
    // A number; nothing for null and anything else.
    std::optional<double> Number() const;
    bool Bool(bool fallback = false) const;

    // Each member of an object: fn(std::string key, JsonView value).
    template <typename Fn>
    void ForEachMember(Fn&& fn) const
    {
        if (!IsObject())
        {
            return;
        }
        size_t at = 1;
        JsonView key;
        JsonView value;
        while (NextMember(at, key, value))
        {
            fn(key.Text(), value);
        }
    }

    // Each item of an array: fn(JsonView value).
    template <typename Fn>
    void ForEachItem(Fn&& fn) const
    {
        if (!IsArray())
        {
            return;
        }
        size_t at = 1;
        JsonView value;
        while (NextItem(at, value))
        {
            fn(value);
        }
    }

    // The value as it was written.
    std::string_view Raw() const { return m_Text; }

private:
    explicit JsonView(std::string_view text) : m_Text(text) {}

    bool NextMember(size_t& at, JsonView& key, JsonView& value) const;
    bool NextItem(size_t& at, JsonView& value) const;

    // One value, without the spaces round it
    std::string_view m_Text;
};

// `text` as a JSON string, its quotes included.
std::string JsonQuote(std::string_view text);

}
