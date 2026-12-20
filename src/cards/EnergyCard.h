#pragma once

#include "common/Parts.h"
#include "common/Style.h"
#include "ha/Messages.h"

#include <array>

namespace Home
{

// The energy the house used today, hour by hour: from the grid, and from the
// solar panels on the roof.
class EnergyCard
{
public:
    void Wire(const Home::Parts& parts);
    // The day, as Home Assistant counted it. `solar`: they have panels.
    void ShowDay(const EnergyDay& day, bool solar);
    // No day to show: `why` in words.
    void ShowNone(std::string_view why);

private:
    static constexpr int kHours = 24;
    struct Bar
    {
        Deki2D::ShapeComponent* grid = nullptr;
        Deki2D::ShapeComponent* solar = nullptr;
        // Local y of the bottom
        float base = 0.0f;
        int shownPixels = -1;
    };
    // `most`: the kWh that fill a bar
    void ShowBar(int hour, float used, float solar, bool now, float most);
    void ShowLegend(bool grid, bool solar);

    std::array<Bar, kHours> m_Bars{};
    Deki2D::TextComponent* m_Total = nullptr;
    Deki2D::TextComponent* m_Note = nullptr;
    Deki2D::TextComponent* m_Solar = nullptr;
    Deki2D::TextComponent* m_Grid = nullptr;
    Deki::Object* m_SolarDot = nullptr;
    Deki::Object* m_GridDot = nullptr;
};

}
