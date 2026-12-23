#pragma once

#include "cards/FaceFrame.h"
#include "common/Parts.h"
#include "common/Style.h"
#include "ha/Messages.h"

#include <array>
#include <optional>
#include <string>
#include <string_view>

namespace Home
{

// All the house used that day, in kWh.
float UsedIn(const EnergyDay& day);

// What a large tile shows of the energy the house used today, hour by hour:
// from the grid, and from the solar panels on the roof (LiveFaces).
class EnergyCard
{
public:
    void Wire(const Home::Parts& parts);
    void Place(const FaceFrame& frame);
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
        int shownPixels = -1;
    };
    // `most`: the kWh that fill a bar
    void ShowBar(int hour, float used, float solar, bool now, float most);
    void ShowLegend(bool grid, bool solar);
    void ShowAgain();

    FaceFrame m_Frame;
    // The bottom of the bars, and how tall one can be, in pixels from there
    float m_Base = 0.0f;
    float m_Tallest = 92.0f;
    // What it shows
    std::optional<EnergyDay> m_Day;
    bool m_HasSolar = false;
    std::string m_Why;

    std::array<Bar, kHours> m_Bars{};
    std::array<Deki::Object*, 4> m_Hours{};
    Deki2D::TextComponent* m_Title = nullptr;
    Deki2D::TextComponent* m_Total = nullptr;
    Deki2D::TextComponent* m_Note = nullptr;
    Deki2D::TextComponent* m_Solar = nullptr;
    Deki2D::TextComponent* m_Grid = nullptr;
    Deki::Object* m_SolarDot = nullptr;
    Deki::Object* m_GridDot = nullptr;
};

}
