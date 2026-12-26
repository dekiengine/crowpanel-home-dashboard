#include "cards/PowerCard.h"

#include "ChartComponent.h"
#include "cards/Sizing.h"

#include <algorithm>
#include <cmath>
#include <string>
#include <format>

namespace Home
{

void PowerCard::Wire(const Parts& parts)
{
    m_Text = parts.Get<Deki2D::TextComponent>("Power");
    m_Chart = parts.Get<Deki2D::ChartComponent>("Chart");
    m_Label = parts.Get<Deki2D::TextComponent>("Power label");
    if (!m_Chart)
    {
        return;
    }
    // Only the line: the chart's own back and grid would draw its whole box.
    for (const std::string part : { "Back", "Grid" })
    {
        if (Deki::Object* o = m_Chart->GetOwner()->FindChildByName(part))
        {
            o->SetActive(false);
        }
    }
    m_Chart->Clear();
    SetShown(ObjectOf(m_Chart), false);
    // The first point at once
    m_ChartTimer = 1000.0f;
}

// The line beside the number on a wide tile, under it on a big one.
void PowerCard::Place(const FaceFrame& frame)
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
    const float textRight = big ? w - 16.0f : 172.0f;
    const bool large = big && w > 300.0f;
    SetLetters(m_Label, large ? 18 : 14);
    SetLetters(m_Text, large ? 46 : 26);
    frame.Put(m_Label, left, textRight, big ? 28.0f : 26.0f);
    // Under the pencil there is the whole width again
    frame.Put(m_Text, 16.0f, textRight, (large ? 74.0f : big ? 62.0f : 58.0f) + (frame.rests ? 18.0f : 0.0f));
    if (m_Chart)
    {
        const float from = big ? 16.0f : 180.0f;
        const float top = big ? (large ? 116.0f : 98.0f) + (frame.rests ? 18.0f : 0.0f) : 20.0f;
        const float wide = EvenPixels(w - 16.0f - from);
        const float tall = EvenPixels(h - 18.0f - top);
        m_Chart->width = wide * OnePixel();
        m_Chart->height = tall * OnePixel();
        frame.Put(m_Chart->GetOwner(), from + wide * 0.5f, top + tall * 0.5f);
    }
}

void PowerCard::Update(float seconds, std::optional<float> watts, bool rests)
{
    SetText(m_Label, watts || rests ? "Power now" : "The power meter does not answer");
    if (!watts)
    {
        m_ShownWatts.reset();
        SetText(m_Text, "");
        return;
    }
    const int rounded = static_cast<int>(std::lround(*watts / 10.0f)) * 10;
    if (rounded != m_ShownWatts)
    {
        m_ShownWatts = rounded;
        SetText(m_Text, std::format("{:.2f} kW", rounded / 1000.0f));
    }
    if (rests)
    {
        return;
    }
    // A point every 5 s: four minutes on the line.
    constexpr float kStep = 5.0f;
    m_ChartTimer += seconds;
    if (m_Chart && m_ChartTimer >= kStep)
    {
        m_ChartTimer = 0.0f;
        m_Chart->maxValue = std::max(m_Chart->maxValue, *watts * 1.15f);
        m_Chart->AddPoint(std::max(0.0f, *watts));
        // Once there is enough of it to be a line
        ++m_Points;
        SetShown(ObjectOf(m_Chart), m_Points >= 6);
    }
}

}
