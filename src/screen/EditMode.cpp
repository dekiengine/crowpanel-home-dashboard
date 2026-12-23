#include "screen/EditMode.h"

#include "common/Bounce.h"

#include <algorithm>
#include <utility>

namespace Home
{

void EditMode::Wire(const Parts& parts, bool guided, Events events)
{
    m_Events = std::move(events);
    m_Guided = guided;
    m_Guide = parts.Find("Edit guide");
    SetShown(m_Guide, false);
    parts.Button("Edit help", [this] { ShowGuide(true); });
    parts.Button("Edit guide ok", [this] { ShowGuide(false); });
    parts.Button("Edit guide shade", [this] { ShowGuide(false); });
    m_Header = parts.Find("Group header");
    m_Bar = parts.Find("Edit bar");
    m_Tip = parts.Find("Edit tip");
    m_Chip = ObjectOf(parts.Button("Edit chip", [this] { m_Events.set(true); }));
    parts.Button("Edit done", [this] { m_Events.set(false); });
    m_Add = ObjectOf(parts.Button("Edit add", [this] { m_Events.add(); }));
    m_Hint = parts.Get<Deki2D::TextComponent>("Edit hint");
    parts.Button("Edit all", [this] { m_Events.all(); });
    m_RoomCover = ObjectOf(parts.Button("Edit card 0", [this] { m_Events.room(); }));
    SetShown(m_RoomCover, false);
    m_RoomDot = parts.Find("Edit card 0 dot");
    m_RoomName = parts.Get<Deki2D::TextComponent>("Edit card 0 title");
    SetShown(m_Tip, false);
}

void EditMode::Set(bool on, bool guide)
{
    m_On = on;
    m_TipFor = 0.0f;
    // The first time, how it works
    ShowGuide(on && guide && !m_Guided);
}

void EditMode::ShowPage(bool fills)
{
    SetShown(m_Add, fills);
    SetText(m_Hint, fills ? "Drag, resize or tap a tile. Show more puts things here"
                          : "Follows Home Assistant. Drag a tile to move it");
}

void EditMode::ShowGuide(bool show)
{
    if (m_GuideOpen && !show && !m_Guided)
    {
        m_Guided = true;
        if (m_Events.guided)
        {
            m_Events.guided();
        }
    }
    m_GuideOpen = show;
}

void EditMode::ShowRoom(bool show, const std::string& name)
{
    SetShown(m_RoomCover, show);
    Bounce(m_RoomDot, show);
    SetTextFit(m_RoomName, name);
}

void EditMode::Update(float seconds, bool free)
{
    m_TipFor = std::max(0.0f, m_TipFor - (free ? seconds : 0.0f));
    SetShown(m_Tip, free && m_TipFor > 0.0f);
    SetShown(m_Bar, m_On && free);
    SetShown(m_Guide, m_GuideOpen && m_On && free);
    SetShown(m_Header, !m_On || !free);
    SetShown(m_Chip, free);
}

}
