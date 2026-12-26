#include "live/LiveVacuum.h"

#include "ha/Can.h"

#include <cmath>
#include <format>

namespace Home
{

void LiveVacuum::Wire(const Parts& parts, const HomeSetup& setup, HomeLink& link)
{
    m_Chip =
        ObjectOf(parts.HomeButton("Robot chip", [this, &link, id = setup.vacuum] { link.Call(TapVacuum(id, m_Vacuum)); }));
    m_Text = parts.Get<Deki2D::TextComponent>("Robot text");
    m_Icon = parts.Get<Deki2D::SpriteComponent>("Robot chip icon");
    SetShown(m_Chip, false);
}

void LiveVacuum::Rest(bool rests)
{
    m_Rests = rests;
    const Entity now = m_Vacuum;
    Show(&now);
}

void LiveVacuum::Show(const Entity* vacuum)
{
    if (!vacuum)
    {
        return;
    }
    m_Vacuum = *vacuum;
    const std::string& state = m_Vacuum.state;
    const bool trouble = state == "error";
    const bool out = state == "cleaning" || state == "returning" || state == "paused";
    SetShown(m_Chip, !m_Rests && vacuum->Available() && (out || trouble));
    std::string says = trouble                ? "Needs help"
                       : state == "cleaning"  ? "Cleaning"
                       : state == "returning" ? "Going home"
                                              : "Paused";
    if (vacuum->battery && !trouble && state != "returning")
    {
        says += std::format(" · {}%", static_cast<int>(std::lround(*vacuum->battery)));
    }
    SetText(m_Text, says);
    if (m_Icon)
    {
        m_Icon->tintColor = trouble ? kWarm : kAccent;
    }
}

}
