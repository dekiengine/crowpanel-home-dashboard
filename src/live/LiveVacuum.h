#pragma once

#include "common/Parts.h"
#include "common/Style.h"
#include "ha/HomeLink.h"

namespace Home
{

// Somebody's own robot vacuum at the top of the screen, there only while it is
// out or wants help: what it does, its battery, and a tap that sends it home.
class LiveVacuum
{
public:
    void Wire(const Parts& parts, const HomeSetup& setup, HomeLink& link);
    // Nothing while Home Assistant has not said.
    void Show(const Entity* vacuum);

private:
    Entity m_Vacuum;
    Deki::Object* m_Chip = nullptr;
    Deki2D::TextComponent* m_Text = nullptr;
    Deki2D::SpriteComponent* m_Icon = nullptr;
};

}
