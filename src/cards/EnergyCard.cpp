#include "cards/EnergyCard.h"

#include <algorithm>
#include <cmath>
#include <format>

namespace Home
{

namespace
{
// The hour's use that fills a bar (more when a real hour used more), and that
// bar's height in pixels
constexpr float kMostKwh = 1.2f;
constexpr float kBarPixels = 92.0f;
}

void EnergyCard::Wire(const Parts& parts)
{
    for (int h = 0; h < kHours; ++h)
    {
        Bar& bar = m_Bars[h];
        bar.grid = parts.Get<Deki2D::ShapeComponent>(std::format("Energy grid {}", h));
        bar.solar = parts.Get<Deki2D::ShapeComponent>(std::format("Energy solar {}", h));
        bar.base = bar.grid ? bar.grid->GetOwner()->GetY() : 0.0f;
    }
    m_Total = parts.Get<Deki2D::TextComponent>("Energy total");
    m_Note = parts.Get<Deki2D::TextComponent>("Energy note");
    m_Solar = parts.Get<Deki2D::TextComponent>("Energy solar text");
    m_Grid = parts.Get<Deki2D::TextComponent>("Energy grid text");
    m_SolarDot = parts.Find("Energy solar dot");
    m_GridDot = parts.Find("Energy grid dot");
}

void EnergyCard::ShowLegend(bool grid, bool solar)
{
    SetShown(m_GridDot, grid);
    SetShown(ObjectOf(m_Grid), grid);
    SetShown(m_SolarDot, solar);
    SetShown(ObjectOf(m_Solar), solar);
}

void EnergyCard::ShowNone(std::string_view why)
{
    SetText(m_Total, "--");
    SetText(m_Note, why);
    ShowLegend(false, false);
    for (int h = 0; h < kHours; ++h)
    {
        ShowBar(h, 0.0f, 0.0f, false, kMostKwh);
    }
}

// The house used what came from the grid, and of what the panels made, what
// was not sent back.
void EnergyCard::ShowDay(const EnergyDay& day, bool solar)
{
    std::array<float, kHours> used{};
    std::array<float, kHours> own{};
    float total = 0.0f;
    float ownTotal = 0.0f;
    float most = kMostKwh;
    for (int h = 0; h < kHours; ++h)
    {
        own[h] = std::max(0.0f, day.solar[h] - day.returned[h]);
        used[h] = day.grid[h] + own[h];
        total += used[h];
        ownTotal += own[h];
        most = std::max(most, used[h]);
    }
    for (int h = 0; h < kHours; ++h)
    {
        ShowBar(h, used[h], own[h], h == day.hour, most);
    }
    SetText(m_Total, std::format("{:.1f} kWh", total));
    const int covered = total > 0.0f ? static_cast<int>(std::lround(ownTotal / total * 100.0f)) : 0;
    SetText(m_Note, solar ? std::format("Solar covered {}%", covered) : std::string("From the grid"));
    SetText(m_Solar, std::format("Solar {:.1f} kWh", ownTotal));
    SetText(m_Grid, std::format("Grid {:.1f} kWh", total - ownTotal));
    ShowLegend(true, solar);
}

void EnergyCard::ShowBar(int hour, float used, float solar, bool now, float most)
{
    Bar& bar = m_Bars[hour];
    const float px = OnePixel();
    const float scale = kBarPixels / most;
    // A busy hour tops out at the bar's height, under the card's title.
    const int usedPixels = std::min(static_cast<int>(std::lround(used * scale)), static_cast<int>(kBarPixels));
    const int solarPixels = std::min(usedPixels, static_cast<int>(std::lround(std::min(solar, used) * scale)));
    const int key = usedPixels * 1000 + solarPixels * 2 + (now ? 1 : 0);
    if (key == bar.shownPixels)
    {
        return;
    }
    bar.shownPixels = key;
    if (usedPixels <= 0)
    {
        // Still to come: a stub on the baseline.
        PlaceUp(bar.solar, bar.base, px);
        PlaceUp(bar.grid, bar.base, 2.0f * px);
        if (bar.solar)
        {
            bar.solar->color.a = 0;
        }
        if (bar.grid)
        {
            bar.grid->color = kTrack;
        }
        return;
    }
    const float solarH = std::max(1, solarPixels) * px;
    const float gridH = std::max(1, usedPixels - solarPixels) * px;
    PlaceUp(bar.solar, bar.base, solarH);
    PlaceUp(bar.grid, bar.base + (solarPixels > 0 ? solarH : 0.0f), gridH);
    if (bar.solar)
    {
        bar.solar->color = solarPixels > 0 ? (now ? kWarm : WithAlpha(kWarm, 0.8f)) : WithAlpha(kWarm, 0.0f);
    }
    if (bar.grid)
    {
        bar.grid->color = now ? kAccent : WithAlpha(kAccent, 0.62f);
    }
}

}
