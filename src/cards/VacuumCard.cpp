#include "cards/VacuumCard.h"

namespace Home
{

void VacuumCard::Wire(const Parts& parts, std::function<void()> press)
{
    m_State = parts.Get<Deki2D::TextComponent>("Vacuum state");
    m_Icon = parts.Get<Deki2D::SpriteComponent>("Vacuum icon");
    m_Button = parts.Get<Deki2D::ShapeComponent>("Vacuum go");
    m_ButtonText = parts.Get<Deki2D::TextComponent>("Vacuum go text");
    m_Chip = parts.Find("Robot chip");
    m_ChipText = parts.Get<Deki2D::TextComponent>("Robot text");
    m_ChipIcon = parts.Get<Deki2D::SpriteComponent>("Robot chip icon");
    parts.Button("Vacuum go", press);
    parts.Button("Robot chip", press);
}

void VacuumCard::Show(const Look& look)
{
    SetText(m_State, look.says);
    SetText(m_ButtonText, look.button);
    SetShown(ObjectOf(m_Button), !look.button.empty());
    SetShown(m_Chip, look.out || look.trouble);
    SetText(m_ChipText, look.says);
    const Deki::Color& colour = look.trouble ? kWarm : look.out ? kAccent : kDim;
    for (Deki2D::SpriteComponent* icon : { m_Icon, m_ChipIcon })
    {
        if (icon)
        {
            icon->tintColor = colour;
        }
    }
}

}
