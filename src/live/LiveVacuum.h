#pragma once

#include "cards/VacuumCard.h"
#include "ha/HomeLink.h"

namespace Home
{

// Somebody's own robot vacuum: what it does, its battery, and a tap that
// sends it out or home.
class LiveVacuum
{
public:
    void Wire(const Parts& parts, const HomeSetup& setup, HomeLink& link);
    // Nothing while Home Assistant has not said.
    void Show(const Entity* vacuum);

private:
    VacuumCard m_Card;
    Entity m_Vacuum;
};

}
