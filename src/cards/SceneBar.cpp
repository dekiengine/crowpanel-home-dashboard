#include "cards/SceneBar.h"

#include <algorithm>
#include <cmath>
#include <format>
#include <utility>

namespace Home
{

namespace
{
// Held this long, a button is to be changed, not run
constexpr float kHoldSeconds = 0.6f;
// The icon of the empty button
constexpr int kPlusIcon = 6;
constexpr int kPencilIcon = 7;

// The icon that suits a scene by a word in its name, in the scene's order
// (gen_scene.py): sun, film, moon, away, power, and a star for any other.
int IconFor(std::string_view name)
{
    struct Word
    {
        std::string_view word;
        int icon;
    };
    // The first that fits: "Film night" is a film
    static constexpr std::array<Word, 22> kWords{ {
        { "film", 1 },  { "movie", 1 }, { "cinema", 1 }, { "tv", 1 },      { "cine", 1 },    { "morning", 0 },
        { "wake", 0 },  { "sun", 0 },   { "day", 0 },    { "bright", 0 },  { "night", 2 },   { "sleep", 2 },
        { "bed", 2 },   { "noche", 2 }, { "away", 3 },   { "leav", 3 },    { "goodbye", 3 }, { "holiday", 3 },
        { "off", 4 },   { "apagar", 4 }, { "dormir", 2 }, { "salir", 3 },
    } };
    std::string small(name);
    for (char& c : small)
    {
        c = c >= 'A' && c <= 'Z' ? static_cast<char>(c + 32) : c;
    }
    const auto word = std::ranges::find_if(kWords, [&small](const Word& w) { return small.contains(w.word); });
    return word != kWords.end() ? word->icon : 5;
}
}

std::string_view SceneIcon(std::string_view name)
{
    static constexpr std::array<std::string_view, 6> kNames{ "sun", "film", "moon", "away", "power", "spark" };
    return kNames[static_cast<size_t>(IconFor(name))];
}

void SceneBar::Wire(const Parts& parts, std::function<void(int)> run)
{
    for (int s = 0; s < kScenes; ++s)
    {
        const std::string name = std::format("Scene {}", s);
        m_Buttons[s] = parts.HomeButton(name, [this, run, s]
                                    {
                                        const bool held = std::exchange(m_Held[s], 0.0f) >= kHoldSeconds;
                                        if (m_Edit && (s >= m_Used || held || m_Editing))
                                        {
                                            // A hold has opened it by now
                                            if (!held)
                                            {
                                                m_Edit(s);
                                            }
                                            return;
                                        }
                                        run(s);
                                    });
        m_Shapes[s] = parts.Get<Deki2D::ShapeComponent>(name);
        m_Names[s] = parts.Get<Deki2D::TextComponent>(std::format("Scene name {}", s));
        for (int k = 0; k < kIcons; ++k)
        {
            m_Icons[s][k] = parts.Find(std::format("Scene icon {} {}", s, k));
        }
    }
    m_Glow = parts.Get<Deki2D::SpriteComponent>("Scene glow");
    Unhide(m_Glow);
}

void SceneBar::Load(const std::vector<std::string>& names)
{
    m_Used = std::min(kScenes, static_cast<int>(names.size()));
    for (int s = 0; s < kScenes; ++s)
    {
        // After the last, one to add another
        const bool add = s == m_Used && m_Edit;
        const bool used = static_cast<size_t>(s) < names.size();
        SetShown(ObjectOf(m_Buttons[s]), used || add);
        SetTextFit(m_Names[s], used ? names[s] : std::string("New scene"));
        m_Suits[s] = used ? IconFor(names[s]) : kPlusIcon;
        if (m_Names[s])
        {
            m_Names[s]->SetColor(m_Rests ? kDim : used ? kText : kDim);
        }
    }
    ShowIcons();
}

void SceneBar::ShowIcons()
{
    for (int s = 0; s < kScenes; ++s)
    {
        const int icon = m_Editing && m_Suits[s] != kPlusIcon ? kPencilIcon : m_Suits[s];
        for (int k = 0; k < kIcons; ++k)
        {
            SetShown(m_Icons[s][k], k == icon);
        }
    }
}

void SceneBar::Rest(bool rests)
{
    m_Rests = rests;
    for (int s = 0; s < kScenes; ++s)
    {
        if (m_Names[s])
        {
            m_Names[s]->SetColor(rests ? kDim : s < m_Used ? kText : kDim);
        }
        for (Deki::Object* o : m_Icons[s])
        {
            if (auto* icon = o ? o->GetComponent<Deki2D::SpriteComponent>() : nullptr)
            {
                icon->tintColor = rests ? kDim : kTold;
            }
        }
    }
}

void SceneBar::ShowEdit(bool edit)
{
    m_Editing = edit;
    ShowIcons();
}

// Counts how long the button is held, and has it changed once that is long
// enough. Its click comes after: the count stays until the next press.
void SceneBar::Hold(int s, float seconds)
{
    if (m_Buttons[s]->GetState() != Deki2D::ButtonState::Pressed)
    {
        m_Down[s] = false;
        return;
    }
    if (!m_Down[s])
    {
        m_Down[s] = true;
        m_Held[s] = 0.0f;
    }
    const float before = m_Held[s];
    m_Held[s] += seconds;
    if (before < kHoldSeconds && m_Held[s] >= kHoldSeconds)
    {
        m_Edit(s);
    }
}

void SceneBar::Update(float seconds)
{
    for (int s = 0; s < kScenes; ++s)
    {
        if (m_Shapes[s])
        {
            if (m_Edit && m_Buttons[s])
            {
                Hold(s, seconds);
            }
            m_Shapes[s]->color = m_Current == s ? kChipOn : kChip;
        }
    }

    // The scene that ran glows under its button. It moves under the new
    // button at once and fades in there, in a tenth of a second at a steady
    // rate, before the scene's rooms start: sliding, or easing in, it would
    // redraw its whole width for a third of a second while the first room fades.
    if (!m_Glow)
    {
        return;
    }
    Deki2D::ButtonComponent* button = m_Current ? m_Buttons[*m_Current] : nullptr;
    if (button)
    {
        const float x = button->GetOwner()->GetWorldX();
        if (std::fabs(m_GlowX - x) > 0.001f)
        {
            m_GlowX = x;
            m_GlowA = 0.0f;
        }
    }
    constexpr float kGlow = 0.55f;
    m_GlowA = MoveTowards(m_GlowA, button ? kGlow : 0.0f, seconds * kGlow / 0.12f);
    m_Glow->GetOwner()->SetWorldPosition(m_GlowX, m_Glow->GetOwner()->GetWorldY());
    m_Glow->tintColor = WithAlpha(kAccent, m_GlowA > 0.01f ? m_GlowA : 0.0f);
}

}
