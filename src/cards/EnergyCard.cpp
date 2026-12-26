#include "cards/EnergyCard.h"

#include "cards/Sizing.h"

#include <algorithm>
#include <cmath>
#include <format>

namespace Home
{

namespace
{
// The hour's use that fills a bar (more when a real hour used more)
constexpr float kMostKwh = 1.2f;
}

float UsedIn(const EnergyDay& day)
{
    float total = 0.0f;
    for (size_t h = 0; h < day.grid.size(); ++h)
    {
        total += day.grid[h] + std::max(0.0f, day.solar[h] - day.returned[h]);
    }
    return total;
}

void EnergyCard::Wire(const Parts& parts)
{
    for (int h = 0; h < kHours; ++h)
    {
        Bar& bar = m_Bars[h];
        bar.grid = parts.Get<Deki2D::ShapeComponent>(std::format("Energy grid {}", h));
        bar.solar = parts.Get<Deki2D::ShapeComponent>(std::format("Energy solar {}", h));
    }
    for (size_t i = 0; i < m_Hours.size(); ++i)
    {
        m_Hours[i] = parts.Find(std::format("Energy hour {}", i * 6));
    }
    m_Title = parts.Get<Deki2D::TextComponent>("Energy title");
    m_Total = parts.Get<Deki2D::TextComponent>("Energy total");
    m_Note = parts.Get<Deki2D::TextComponent>("Energy note");
    m_Solar = parts.Get<Deki2D::TextComponent>("Energy solar text");
    m_Grid = parts.Get<Deki2D::TextComponent>("Energy grid text");
    m_SolarDot = parts.Find("Energy solar dot");
    m_GridDot = parts.Find("Energy grid dot");
}

// The bars beside the total on a wide tile, under it on a big one.
void EnergyCard::Place(const FaceFrame& frame)
{
    if (frame == m_Frame)
    {
        return;
    }
    m_Frame = frame;
    const float w = frame.width;
    const float h = frame.height;
    const bool big = frame.IsBig();
    // Clear of the pencil
    const float left = frame.rests ? 64.0f : 16.0f;
    const float textRight = big ? w * 0.6f : 172.0f;
    const bool large = big && w > 300.0f;
    SetLetters(m_Title, large ? 18 : 14);
    SetLetters(m_Total, large ? 46 : 26);
    SetLetters(m_Note, large ? 15 : 12);
    frame.Put(m_Title, left, textRight, big ? 28.0f : 26.0f);
    // Under the pencil there is the whole width again
    const float down = frame.rests ? 18.0f : 0.0f;
    frame.Put(m_Total, 16.0f, textRight, (large ? 72.0f : big ? 62.0f : 58.0f) + down);
    frame.Put(m_Note, 16.0f, textRight, (large ? 112.0f : big ? 92.0f : 86.0f) + down);
    const float legend = w - 124.0f;
    frame.Put(m_SolarDot, legend, 28.0f);
    frame.Put(m_Solar, legend + 12.0f, w - 10.0f, 28.0f);
    frame.Put(m_GridDot, legend, 50.0f);
    frame.Put(m_Grid, legend + 12.0f, w - 10.0f, 50.0f);

    const float from = big ? 16.0f : 180.0f;
    const float pitch = std::max(4.0f, std::floor((w - 16.0f - from) / static_cast<float>(kHours)));
    const float bar = std::max(3.0f, pitch - (pitch > 8.0f ? 4.0f : 2.0f));
    // In the middle of the room there is
    const float start = from + std::floor((w - 16.0f - from - pitch * static_cast<float>(kHours)) * 0.5f);
    const float base = h - 28.0f;
    m_Base = (h * 0.5f - base) * OnePixel();
    m_Tallest = base - (big ? (large ? 134.0f : 114.0f) + down : 18.0f);
    for (int i = 0; i < kHours; ++i)
    {
        const float x = start + pitch * static_cast<float>(i) + bar * 0.5f;
        for (Deki2D::ShapeComponent* part : { m_Bars[i].grid, m_Bars[i].solar })
        {
            if (part)
            {
                part->width = bar * OnePixel();
                frame.Put(part->GetOwner(), x, base);
            }
        }
        m_Bars[i].shownPixels = -1;
        if (i % 6 == 0)
        {
            frame.Put(m_Hours[static_cast<size_t>(i / 6)], std::round(x), h - 13.0f);
        }
    }
    ShowAgain();
}

void EnergyCard::ShowAgain()
{
    m_Day ? ShowDay(EnergyDay(*m_Day), m_HasSolar) : ShowNone(std::string(m_Why));
}

void EnergyCard::ShowLegend(bool grid, bool solar)
{
    grid = grid && m_Frame.IsBig();
    solar = solar && m_Frame.IsBig();
    SetShown(m_GridDot, grid);
    SetShown(ObjectOf(m_Grid), grid);
    SetShown(m_SolarDot, solar);
    SetShown(ObjectOf(m_Solar), solar);
}

void EnergyCard::ShowNone(std::string_view why)
{
    m_Day.reset();
    m_Why = why;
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
    m_Day = day;
    m_HasSolar = solar;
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
    const float scale = m_Tallest / most;
    // A busy hour tops out at the bar's height, under what is over it.
    const int usedPixels = std::min(static_cast<int>(std::lround(used * scale)), static_cast<int>(m_Tallest));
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
        PlaceUp(bar.solar, m_Base, px);
        PlaceUp(bar.grid, m_Base, 2.0f * px);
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
    PlaceUp(bar.solar, m_Base, solarH);
    PlaceUp(bar.grid, m_Base + (solarPixels > 0 ? solarH : 0.0f), gridH);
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
