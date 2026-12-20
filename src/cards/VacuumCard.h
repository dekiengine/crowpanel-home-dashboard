#pragma once

// The robot vacuum: its card on the second page, with what it does and a
// button that sends it out or home, and its chip in the header, there only
// while it is out or wants help.

#include "common/Parts.h"
#include "common/Style.h"

#include <functional>
#include <string>

namespace Home
{

class VacuumCard
{
public:
    void Wire(const Parts& parts, std::function<void()> press);

    struct Look
    {
        // "Cleaning · 80%"
        std::string says{};
        // On the button; empty for none
        std::string button{};
        // In the header too
        bool out = false;
        bool trouble = false;
    };
    void Show(const Look& look);

private:
    Deki2D::TextComponent* m_State = nullptr;
    Deki2D::SpriteComponent* m_Icon = nullptr;
    Deki2D::ShapeComponent* m_Button = nullptr;
    Deki2D::TextComponent* m_ButtonText = nullptr;
    Deki::Object* m_Chip = nullptr;
    Deki2D::TextComponent* m_ChipText = nullptr;
    Deki2D::SpriteComponent* m_ChipIcon = nullptr;
};

}
