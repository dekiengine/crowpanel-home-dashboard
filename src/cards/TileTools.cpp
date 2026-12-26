#include "cards/TileTools.h"

#include <utility>

namespace Home
{

void TileTools::Wire(const Parts& parts, Events events)
{
    m_Events = std::move(events);
    m_Root = parts.Find("Tile tools");
    m_Buttons = parts.Find("Tile tools buttons");
    m_Hint = parts.Find("Tile tools hint");
    parts.Button("Tile off", [this] { m_Events.remove(); });
    parts.Button("Tile swap", [this] { m_Events.replace(); });
    m_Name = ObjectOf(parts.HomeButton("Tile name", [this] { m_Events.rename(); }));
    m_NameText = parts.Get<Deki2D::TextComponent>("Tile name text");
}

void TileTools::Rest(bool rests)
{
    if (m_NameText)
    {
        m_NameText->SetColor(rests ? kDim : kText);
    }
}

void TileTools::Show(bool shown, bool picked, bool named)
{
    SetShown(m_Name, named);
    SetShown(m_Root, shown);
    SetShown(m_Buttons, picked);
    SetShown(m_Hint, !picked);
}

}
