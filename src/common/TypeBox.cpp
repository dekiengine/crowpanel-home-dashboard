#include "common/TypeBox.h"

#include "BitmapFont.h"
#include "FocusSystem.h"
#include "InputCollider.h"
#include "KeyboardComponent.h"
#include "TextareaComponent.h"

#include <algorithm>
#include <cmath>

namespace Home
{

namespace
{
using Deki2D::KeyboardAction;
using Deki2D::KeyboardMode;

// On every page of the keyboard, the key it is: shift on the letters, and the
// one that takes a character away
constexpr const char* kShiftKey = "Key19";
constexpr const char* kEraseKey = "Key27";
}

void TypeBox::Wire(const Parts& parts, const std::string& box, const std::string& keys)
{
    m_Box = parts.Get<Deki2D::TextareaComponent>(box);
    m_Keys = parts.Get<Deki2D::KeyboardComponent>(keys);
    m_KeyObject = ObjectOf(m_Keys);
    m_Glaze.Wire(m_KeyObject);
    m_Shifts = { parts.Find(keys + " shift"), parts.Find(keys + " shift on"), parts.Find(keys + " shift lock") };
    if (m_Keys)
    {
        m_Keys->target.Set(nullptr);
        m_Keys->AddOnKeyCallback([this](KeyboardAction action, const char* typed) { Key(action, typed); });
    }
    if (!m_Box)
    {
        return;
    }
    m_Text = In<Deki2D::TextComponent>(m_Box->GetOwner(), "Text");
    m_Cursor = m_Box->GetOwner()->FindChildByName("Cursor");
    m_Box->AddOnTextChangedCallback(
        [this](const std::string& now)
        {
            if (!m_Writing)
            {
                m_Edit.Follow(now, static_cast<size_t>(m_Kind.most));
                Apply();
            }
        });
    // The box's own reference to it is not there yet this early
    if (auto* hit = m_Box->GetOwner()->GetComponent<DekiInput::InputCollider>())
    {
        hit->onPointerDown.push_back([this](float x, float) { MoveTo(x); });
        hit->onPointerMove.push_back(
            [this, hit](float x, float)
            {
                if (hit->IsPressed())
                {
                    MoveTo(x);
                }
            });
    }
}

void TypeBox::Start(const std::string& text, const Kind& kind)
{
    m_Kind = kind;
    m_Case.Start(kind.capitals);
    if (m_Box)
    {
        m_Box->maxLength = kind.most;
        m_Box->placeholder = kind.placeholder;
        m_Box->password = kind.secret;
    }
    if (m_Keys)
    {
        m_Keys->mode = kind.numbers ? KeyboardMode::Symbols : KeyboardMode::Lower;
    }
    SetText(text);
}

void TypeBox::SetText(const std::string& text)
{
    m_Edit.Set(text);
    m_From = 0;
    Apply();
}

std::string TypeBox::Text() const
{
    return m_Edit.Text();
}

bool TypeBox::IsSecret() const
{
    return m_Box && m_Box->password;
}

void TypeBox::SetSecret(bool secret)
{
    if (m_Box)
    {
        m_Box->password = secret;
        m_Box->SyncParts();
        ShowPlace(true);
    }
}

void TypeBox::Key(KeyboardAction action, const char* typed)
{
    switch (action)
    {
        case KeyboardAction::Type:
        case KeyboardAction::Space:
            m_Edit.Insert(typed, static_cast<size_t>(m_Kind.most));
            // Back to the letters after a number or a sign and a space; an
            // address goes on with more of them
            if (action == KeyboardAction::Space && !m_Kind.numbers && m_Keys && m_Keys->mode != KeyboardMode::Upper)
            {
                m_Keys->mode = KeyboardMode::Lower;
            }
            Apply();
            break;
        case KeyboardAction::Backspace:
            m_Edit.Erase();
            Apply();
            break;
        case KeyboardAction::Enter:
            if (m_Box)
            {
                m_Box->Enter();
            }
            break;
        case KeyboardAction::Shift: m_Case.Press(); [[fallthrough]];
        case KeyboardAction::Letters:
            if (m_Keys)
            {
                m_Keys->mode = KeyboardMode::Lower;
            }
            ShowLetters();
            break;
        default: break;
    }
}

// The text as it is now, in the box.
void TypeBox::Apply()
{
    if (m_Box)
    {
        const ScopedFlag writing(m_Writing);
        m_Box->SetText(m_Edit.Text());
    }
    m_Case.Typed(m_Edit);
    ShowLetters();
    ShowPlace(true);
}

void TypeBox::ShowLetters()
{
    if (m_Keys && (m_Keys->mode == KeyboardMode::Lower || m_Keys->mode == KeyboardMode::Upper))
    {
        m_Keys->mode = m_Case.Now() == LetterCase::Case::Small ? KeyboardMode::Lower : KeyboardMode::Upper;
    }
}

float TypeBox::WidthOf(size_t from, size_t to) const
{
    const Deki2D::BitmapFont* font = m_Text ? m_Text->GetDrawnFont() : nullptr;
    return font && to > from ? static_cast<float>(font->MeasureWidth(m_Shown.c_str() + from, to - from)) * OnePixel()
                             : 0.0f;
}

// The place under the finger.
void TypeBox::MoveTo(float x)
{
    if (!m_Text || !m_Box)
    {
        return;
    }
    const float left = m_Box->GetOwner()->GetWorldX() + m_Text->GetOwner()->GetX() - m_Text->width * 0.5f;
    size_t at = m_From;
    while (at < m_Shown.size())
    {
        const size_t next = TextEdit::After(m_Shown, at);
        if (left + (WidthOf(m_From, at) + WidthOf(m_From, next)) * 0.5f > x)
        {
            break;
        }
        at = next;
    }
    if (IsSecret())
    {
        // A star is one byte, what it stands for can be more
        size_t byte = 0;
        for (size_t i = 0; i < at; ++i)
        {
            byte = TextEdit::After(m_Edit.Text(), byte);
        }
        at = byte;
    }
    m_Edit.MoveTo(at);
    m_Case.Typed(m_Edit);
    ShowLetters();
    ShowPlace(true);
}

// The part of the text that fits, with the place to type in it. `now`: it
// moved, and is to be seen at once.
void TypeBox::ShowPlace(bool now)
{
    if (!m_Text || !m_Box || !m_Cursor)
    {
        return;
    }
    const std::string& text = m_Edit.Text();
    size_t at = m_Edit.At();
    if (IsSecret())
    {
        m_Shown.assign(TextEdit::Count(text), '*');
        at = TextEdit::Count(std::string_view(text).substr(0, at));
    }
    else
    {
        m_Shown = text;
    }
    const float room = m_Text->width - 3.0f * OnePixel();
    m_From = std::min(m_From, at);
    while (m_From < at && WidthOf(m_From, at) > room)
    {
        m_From = TextEdit::After(m_Shown, m_From);
    }
    // No empty room at the end while there is more in front
    while (m_From > 0 && WidthOf(TextEdit::Before(m_Shown, m_From), m_Shown.size()) <= room)
    {
        m_From = TextEdit::Before(m_Shown, m_From);
    }
    size_t end = m_Shown.size();
    while (end > at && WidthOf(m_From, end) > room)
    {
        end = TextEdit::Before(m_Shown, end);
    }
    m_Part = m_Shown.substr(m_From, end - m_From);
    m_Text->SetAlign(Deki2D::TextAlign::Left);
    Home::SetText(m_Text, m_Part);
    const float x = m_Text->GetOwner()->GetX() - m_Text->width * 0.5f + WidthOf(m_From, at) + OnePixel();
    m_Cursor->SetLocalPosition(WholePixels(x), m_Cursor->GetY());
    if (now && m_Box->HasFocus())
    {
        // It blinks from here on
        m_Box->OnFocusChanged(true);
    }
}

// The icons on the keys, in place of what the keyboard writes there.
void TypeBox::ShowKeys()
{
    if (!m_Keys || !m_KeyObject)
    {
        return;
    }
    const bool letters = m_Keys->mode == KeyboardMode::Lower || m_Keys->mode == KeyboardMode::Upper;
    for (size_t s = 0; s < m_Shifts.size(); ++s)
    {
        SetShown(m_Shifts[s], letters && s == static_cast<size_t>(m_Case.Now()));
    }
    const auto show = [this](const char* key, bool label) { SetShown(m_KeyObject->FindChildByName(key), label); };
    show(kShiftKey, !letters);
    show(kEraseKey, false);
}

void TypeBox::Update(float seconds)
{
    if (!m_Box)
    {
        return;
    }
    const bool shown = m_Box->GetOwner()->IsActiveInHierarchy();
    const bool focused = Deki2D::FocusSystem::GetFocused() == m_Box;
    if (shown != focused)
    {
        // A press anywhere takes the focus off the box
        Deki2D::FocusSystem::SetFocus(shown ? m_Box : nullptr);
    }
    if (!shown)
    {
        return;
    }
    m_Case.Update(seconds);
    ShowKeys();
    m_Glaze.Update(m_Keys && m_Keys->mode == KeyboardMode::Symbols);
    // The box laid itself out anew, for its end
    if (m_Text && m_Text->GetText() != m_Part)
    {
        ShowPlace(false);
    }
}

}
