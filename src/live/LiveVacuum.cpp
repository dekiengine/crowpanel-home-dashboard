#include "live/LiveVacuum.h"

#include "ha/Can.h"

#include <cmath>
#include <format>

namespace Home
{

void LiveVacuum::Wire(const Parts& parts, const HomeSetup& setup, HomeLink& link)
{
    m_Card.Wire(parts,
                [this, &link, id = setup.vacuum] { link.Call(TapVacuum(id, m_Vacuum)); });
    m_Card.Show({ .says = "Waiting for it" });
}

void LiveVacuum::Show(const Entity* vacuum)
{
    if (!vacuum)
    {
        return;
    }
    m_Vacuum = *vacuum;
    const std::string& state = m_Vacuum.state;
    const bool known = vacuum->Available();
    const bool cleaning = state == "cleaning";
    std::string says = !known                    ? "No answer"
                       : cleaning                ? "Cleaning"
                       : state == "docked"    ? "Docked"
                       : state == "returning" ? "Going home"
                       : state == "paused"    ? "Paused"
                       : state == "error"     ? "Needs help"
                                                 : "Idle";
    if (known && vacuum->battery && state != "error" && state != "returning")
    {
        says += std::format(" · {}%", static_cast<int>(std::lround(*vacuum->battery)));
    }
    m_Card.Show({ .says = says,
                  .button = !known ? "" : !cleaning ? "Clean" : GoesHome(m_Vacuum) ? "Go home" : "Stop",
                  .out = known && (cleaning || state == "returning" || state == "paused"),
                  .trouble = known && state == "error" });
}

}
