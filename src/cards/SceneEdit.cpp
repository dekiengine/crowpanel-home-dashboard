#include "cards/SceneEdit.h"

#include "KeyboardComponent.h"
#include "TextareaComponent.h"
#include "ha/Words.h"

#include <algorithm>
#include <format>
#include <utility>

namespace Home
{

void SceneEdit::Wire(const Parts& parts, Events events)
{
    m_Events = std::move(events);
    m_Card = parts.Find("Group scene edit");
    m_Main = parts.Find("Scene edit main");
    m_Typing = parts.Find("Scene edit typing");
    m_Title = parts.Get<Deki2D::TextComponent>("Scene edit title");
    m_Note = parts.Get<Deki2D::TextComponent>("Scene edit note");
    m_Text = parts.Get<Deki2D::TextareaComponent>("Scene edit name");
    m_Keys = parts.Get<Deki2D::KeyboardComponent>("Scene edit keys");
    for (int p = 0; p < kParts; ++p)
    {
        Row& row = m_Rows[p];
        row.self = ObjectOf(parts.Button(std::format("Scene part {}", p),
                                         [this, p]
                                         {
                                             m_Chosen[p] = !m_Chosen[p];
                                             Show();
                                         }));
        row.state = parts.Get<Deki2D::TextComponent>(std::format("Scene part state {}", p));
        row.track = parts.Get<Deki2D::ShapeComponent>(std::format("Scene part track {}", p));
        row.knob = parts.Get<Deki2D::ShapeComponent>(std::format("Scene part knob {}", p));
    }
    parts.Button("Scene edit close", [this] { Close(); });
    parts.Button("Scene edit rename", [this] { ShowNaming(true); });
    parts.Button("Scene edit use", [this] { TakeName(); });
    parts.Button("Scene edit cancel", [this] { m_Name.empty() ? Close() : ShowNaming(false); });
    parts.Button("Scene edit keep",
                 [this]
                 {
                     if (std::ranges::contains(m_Chosen, true))
                     {
                         m_Events.keep(m_Button, m_Name, m_Chosen);
                         Close();
                     }
                 });
    m_Empty = ObjectOf(parts.Button("Scene edit empty",
                                    [this]
                                    {
                                        if (m_Sure <= 0.0f)
                                        {
                                            m_Sure = 3.0f;
                                            SetText(m_EmptyText, "Tap again to remove it");
                                            return;
                                        }
                                        m_Events.empty(m_Button);
                                        Close();
                                    }));
    m_EmptyText = parts.Get<Deki2D::TextComponent>("Scene edit empty text");
    if (m_Text)
    {
        m_Text->AddOnSubmitCallback([this](const std::string&) { TakeName(); });
    }
}

void SceneEdit::Open(int button, const ScenePlan& scene)
{
    m_Open = true;
    m_Button = button;
    m_Name = scene.name;
    m_Known = !scene.name.empty();
    m_Theirs = !scene.entity.empty();
    m_Sure = 0.0f;
    const Counts counts = m_Events.count();
    for (int p = 0; p < kParts; ++p)
    {
        // What it sets now; a new one starts with all but the plugs, which
        // are often things that had better stay as they are
        const bool has = std::ranges::contains(scene.kept, static_cast<Part>(p), &PartOf);
        m_Chosen[p] = counts[p].all > 0 && (scene.kept.empty() ? static_cast<Part>(p) != Part::Others : has);
    }
    m_Events.opened(true);
    SetShown(m_Card, true);
    // A new one is named first
    ShowNaming(!m_Known);
}

void SceneEdit::Close()
{
    if (m_Open)
    {
        m_Open = false;
        SetShown(m_Card, false);
        m_Events.opened(false);
    }
}

void SceneEdit::ShowNaming(bool naming)
{
    m_Naming = naming;
    SetShown(m_Main, !naming);
    SetShown(m_Typing, naming);
    if (naming)
    {
        if (m_Text)
        {
            m_Text->SetText(m_Name);
        }
        if (m_Keys)
        {
            m_FirstLetter = m_Name.empty();
            m_Keys->mode = m_Name.empty() ? Deki2D::KeyboardMode::Upper : Deki2D::KeyboardMode::Lower;
        }
    }
    Show();
}

void SceneEdit::TakeName()
{
    std::string name = m_Text ? m_Text->text : std::string();
    const size_t from = name.find_first_not_of(' ');
    if (from == std::string::npos)
    {
        return;
    }
    name = name.substr(from, name.find_last_not_of(' ') + 1 - from);
    if (m_Known && name != m_Name)
    {
        m_Events.rename(m_Button, name);
    }
    m_Name = name;
    ShowNaming(false);
}

void SceneEdit::Update(float seconds)
{
    if (!m_Open)
    {
        return;
    }
    if (m_Naming && m_FirstLetter && m_Text && m_Keys && !m_Text->text.empty())
    {
        m_FirstLetter = false;
        m_Keys->mode = Deki2D::KeyboardMode::Lower;
    }
    if (m_Sure > 0.0f)
    {
        m_Sure -= seconds;
        if (m_Sure <= 0.0f)
        {
            Show();
        }
    }
    m_CountIn -= seconds;
    if (m_CountIn <= 0.0f && !m_Naming)
    {
        Show();
    }
}

void SceneEdit::Show()
{
    m_CountIn = 0.5f;
    SetTextFit(m_Title, m_Naming ? "Name of the button" : Drawable(m_Name));
    if (m_Naming)
    {
        return;
    }
    SetText(m_Note, m_Theirs ? "Now a scene of Home Assistant" : "Set your home as you like it, then keep it");
    const Counts counts = m_Events.count();
    for (int p = 0; p < kParts; ++p)
    {
        const Row& row = m_Rows[p];
        const Count& c = counts[p];
        SetText(row.state, c.all == 0                                ? std::string("None set up")
                           : !m_Chosen[p]                            ? std::string("Left as they are")
                           : static_cast<Part>(p) == Part::Blinds ? std::format("{} of {} open now", c.on, c.all)
                                                                     : std::format("{} of {} on now", c.on, c.all));
        SetShown(ObjectOf(row.track), c.all > 0);
        SetShown(ObjectOf(row.knob), c.all > 0);
        if (row.track && row.knob)
        {
            row.track->color = m_Chosen[p] ? kAccent : kTrack;
            const Deki::Object* track = row.track->GetOwner();
            row.knob->GetOwner()->SetLocalPosition(track->GetX() + (m_Chosen[p] ? 11.0f : -11.0f) * OnePixel(),
                                                   track->GetY());
        }
    }
    SetShown(m_Empty, m_Known);
    if (m_Sure <= 0.0f)
    {
        SetText(m_EmptyText, "Remove this button");
    }
}

}
