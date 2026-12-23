#include "cards/TileTools.h"

#include <format>
#include <utility>

namespace Home
{

void TileTools::Wire(const Parts& parts, Events events)
{
    m_Events = std::move(events);
    m_Root = parts.Find("Tile tools");
    m_Buttons = parts.Find("Tile tools buttons");
    m_Hint = parts.Find("Tile tools hint");
    for (int s = 0; s < 3; ++s)
    {
        const std::string name = std::format("Tile size {}", s);
        parts.Button(name, [this, s] { m_Events.size(static_cast<TileSize>(s)); });
        m_Sizes[s] = parts.Get<Deki2D::ShapeComponent>(name);
        m_Texts[s] = parts.Get<Deki2D::TextComponent>(name + " text");
    }
    parts.Button("Tile back", [this] { m_Events.move(-1); });
    parts.Button("Tile on", [this] { m_Events.move(1); });
    parts.Button("Tile off", [this] { m_Events.remove(); });
    parts.Button("Tile swap", [this] { m_Events.replace(); });
    m_Name = ObjectOf(parts.Button("Tile name", [this] { m_Events.rename(); }));
}

void TileTools::Show(bool shown, std::optional<TileSize> size, bool named)
{
    SetShown(m_Name, named);
    SetShown(m_Root, shown);
    SetShown(m_Buttons, size.has_value());
    SetShown(m_Hint, !size);
    for (size_t s = 0; size && s < m_Sizes.size(); ++s)
    {
        const bool now = *size == static_cast<TileSize>(s);
        if (m_Sizes[s] && m_Texts[s])
        {
            m_Sizes[s]->color = now ? kAccent : kChip;
            m_Texts[s]->SetColor(now ? kDarkText : kText);
        }
    }
}

}
