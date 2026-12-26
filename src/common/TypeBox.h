#pragma once

// A text box and the keyboard on the screen under it, as on a phone: a tap in
// the text puts the place to type there, and a finger along it moves it; the
// capitals are for one letter, or stay with a double tap.
//
// Deki's own box and keyboard type at the end only. Here the keyboard types
// into nothing, and what its keys do is done to the text here.

#include "common/KeyGlaze.h"
#include "common/Parts.h"
#include "common/TextEdit.h"
#include "common/Style.h"

#include <array>
#include <string>

namespace Deki2D
{
class KeyboardComponent;
class TextareaComponent;
enum class KeyboardAction : uint8_t;
}

namespace Home
{

class TypeBox
{
public:
    struct Kind
    {
        // A sentence starts with a capital: names
        bool capitals = false;
        // The numbers first: addresses and codes
        bool numbers = false;
        // Dots in its place
        bool secret = false;
        int most = 64;
        std::string placeholder{};
    };

    // Those objects of the scene; `keys` has its icons beside it.
    void Wire(const Parts& parts, const std::string& box, const std::string& keys);
    void Start(const std::string& text, const Kind& kind);
    void SetText(const std::string& text);
    // What is typed so far
    std::string Text() const;
    bool IsSecret() const;
    void SetSecret(bool secret);

    // Each frame. While the box is on the screen a computer's keyboard types
    // into it too.
    void Update(float seconds);

    Deki2D::TextareaComponent* Box() const { return m_Box; }

private:
    void Key(Deki2D::KeyboardAction action, const char* typed);
    void Apply();
    void MoveTo(float x);
    // The letters, small or not, unless the numbers show
    void ShowLetters();
    void ShowPlace(bool now);
    void ShowKeys();
    float WidthOf(size_t from, size_t to) const;

    Deki2D::TextareaComponent* m_Box = nullptr;
    Deki2D::KeyboardComponent* m_Keys = nullptr;
    Deki2D::TextComponent* m_Text = nullptr;
    Deki::Object* m_Cursor = nullptr;
    // For small letters, one capital, and all capitals
    std::array<Deki::Object*, 3> m_Shifts{};
    Deki::Object* m_KeyObject = nullptr;

    TextEdit m_Edit;
    LetterCase m_Case;
    KeyGlaze m_Glaze;
    Kind m_Kind;
    // The box's text, or a star for each character
    std::string m_Shown;
    // The first character in the box, when there are more than fit
    size_t m_From = 0;
    std::string m_Part;
    // It is this that changes the box's text
    bool m_Writing = false;
};

}
